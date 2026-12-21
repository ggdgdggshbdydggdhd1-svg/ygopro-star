#pragma once

// 操作倒计时告警 —— 与服务端 STOC_TIME_LIMIT 的权威值一一对应。
//
// 萌卡服务端的计时不是一条直线：
//   * TimerTick(): time_elapsed++，time_elapsed >= time_limit[last_response] 判超时；
//   * TimeConfirm(): <10s 的确认往返由 time_compensator 吸收，不扣 time_limit；
//   * GetResponse(): 扣除本次耗时后，合法操作 +1 秒补时（time_backed 次数预算内）；
//   * WaitforResponse(): 广播 left_time = time_limit[playerid]（已含补时）；
//   * 观战/重连补包: left_time = time_limit - time_elapsed（实时值）。
// 因此不能自跑一个固定 30 秒计时器：那会与服务端真实剩余时间错位。
// 这里把每个 STOC_TIME_LIMIT 当作锚点重校准，本地只在两个包之间插值，
// 补时让数字回升时同步抬升播报基准、不倒播。
//
// 性能约束（重要）：本模块的 Poll/Show/Speak 都在渲染主线程上调用。
// 早期版本在这里做 SAPI COM 冷启动（CoCreateInstance + 每秒 IDispatch 调用），
// 语音引擎初始化会同步阻塞主循环数秒，直接导致掉帧/超时。
// 现在语音改为离线预合成的 WAV（timer_voice\NN.wav）+ PlaySound(SND_ASYNC)，
// 运行期不创建 COM 对象、不做语音合成，主线程只做一次异步播放调用。

#include <cstdio>
#include <cstring>
#include <cwchar>
#include <chrono>
#include <mutex>
#include <algorithm>
#include <vector>
#include <string>
#include <thread>
#include <utility>
#ifdef _WIN32
#include <windows.h>
#include <mmsystem.h>
#pragma comment(lib, "winmm.lib")
#endif

namespace ygo {

struct TimerAlertConfig {
	int alert_at{ 30 };       // 剩余多少秒进入告警（打字倒计时）
	int banner{ 1 };          // 屏幕中央大字横幅
	int voice{ 1 };           // 语音播报
	int speak_every{ 1 };     // 每减少几秒播报一次
	int typewriter_ms{ 45 };  // 打字机每字间隔
	int volume{ 100 };        // 语音音量 0..100（播放时对 PCM 做缩放）
	int rate{ 0 };            // 保留：离线音频已按固定语速生成
};

class TimerAlert {
public:
	struct View {
		bool visible{ false };   // 是否处于告警区
		bool entered{ false };   // 本次刚进入告警
		bool changed{ false };   // 权威秒数发生变化（大字重新打字）
		bool resync{ false };    // 收到服务端新包（补时重校准）
		int left{ 0 };           // 当前剩余秒数（锚点插值 / 包重校准）
		int speak_left{ -1 };    // 本次需要播报的秒数，-1 表示不播
		const wchar_t* speech{ nullptr }; // 语音文本（保留给测试/日志，不用于合成）
	};

	static long long NowMs() {
		using namespace std::chrono;
		return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
	}

	static TimerAlertConfig& Cfg() {
		static TimerAlertConfig cfg = LoadCfg();
		return cfg;
	}

	// 在 STOC_TIME_LIMIT 分支调用。lplayer 是 LocalPlayer(pkt->player)，
	// 只有 0（自己）参与告警；对方计时时不改自己的锚点。
	static void OnServerTime(int lplayer, unsigned short left_time) {
		if(lplayer != 0)
			return;
		std::lock_guard<std::mutex> lk(Mutex());
		State& s = Get();
		s.has_anchor = true;
		s.server_left = static_cast<int>(left_time);
		s.anchor_left = static_cast<int>(left_time);
		s.anchor_ms = NowMs();
		s.new_round = true;
		// 补时 +1 秒会让权威值回升：把播报基准抬到新值，避免旧基准导致倒播/连播
		if(s.spoken_left >= 0 && s.spoken_left < static_cast<int>(left_time))
			s.spoken_left = static_cast<int>(left_time);
		s.last_left = -1;
	}

	// 客户端提交 CTOS_RESPONSE 时服务端即停止本轮计时；
	// 清掉锚点，避免在两个 STOC_TIME_LIMIT 之间继续插值误报。
	static void OnResponseSent() {
		std::lock_guard<std::mutex> lk(Mutex());
		Get() = State{};
	}

	static void Reset() {
		std::lock_guard<std::mutex> lk(Mutex());
		Get() = State{};
	}

	// active: 处于正式对局；selfTiming: 服务端当前计时方是自己 (time_player == 0)
	static View Poll(bool active, bool selfTiming) {
		View v;
		std::lock_guard<std::mutex> lk(Mutex());
		State& s = Get();
		const TimerAlertConfig& c = Cfg();
		if(!active || !selfTiming || !s.has_anchor || c.alert_at <= 0) {
			s.visible = false;
			s.last_left = -1;
			s.spoken_left = -1;
			s.new_round = false;
			return v;
		}
		const long long now = NowMs();
		const long long elapsed = (now - s.anchor_ms) / 1000;
		int left = s.anchor_left - static_cast<int>(elapsed);
		if(left < 0) left = 0;
		if(left > 60000) left = 60000;
		v.resync = s.new_round;
		s.new_round = false;
		if(left <= 0 || left > c.alert_at) {
			s.visible = false;
			s.last_left = -1;
			s.spoken_left = -1;
			return v;
		}
		v.visible = true;
		v.left = left;
		if(!s.visible) {
			s.visible = true;
			v.entered = true;
			s.last_left = -1;
			s.spoken_left = -1;
		}
		if(left != s.last_left) {
			v.changed = true;
			if(s.last_left >= 0 && left > s.last_left)
				s.spoken_left = left; // 补时回升：从新权威值重新往下数
			s.last_left = left;
		}
		if(c.voice > 0 && c.speak_every > 0) {
			const int step = (std::max)(1, c.speak_every);
			if(s.spoken_left < 0 || s.spoken_left - left >= step) {
				static wchar_t speech_buf[128];
				static wchar_t num_buf[32];
				const wchar_t* cn = ChineseNumber(left, num_buf, 32);
				if(s.spoken_left < 0)
					std::swprintf(speech_buf, 128, L"还剩%ls秒，请尽快操作", cn);
				else
					std::swprintf(speech_buf, 128, L"%ls", cn);
				v.speech = speech_buf;
				v.speak_left = left;
				s.spoken_left = left;
			}
		}
		return v;
	}

	// 把 1..99 转成中文读法（离线音频生成与测试用）
	static const wchar_t* ChineseNumber(int n, wchar_t* buf, size_t cap) {
		static const wchar_t* d[] = { L"零", L"一", L"二", L"三", L"四", L"五", L"六", L"七", L"八", L"九" };
		if(n <= 0) return d[0];
		if(n < 10) return d[n];
		if(n < 20) {
			if(n == 10) return L"十";
			std::swprintf(buf, cap, L"十%ls", d[n - 10]);
			return buf;
		}
		if(n < 100) {
			const int t = n / 10;
			const int o = n % 10;
			if(o == 0)
				std::swprintf(buf, cap, L"%ls十", d[t]);
			else
				std::swprintf(buf, cap, L"%ls十%ls", d[t], d[o]);
			return buf;
		}
		std::swprintf(buf, cap, L"%d", n);
		return buf;
	}

	// 提前在后台线程把 100 条 WAV 读进内存。调用一次即可，线程安全。
	// 若把加载留到读秒当场做，每秒首次播报会同步读文件 + 缩放 PCM，
	// 实测给主线程带来 6~12ms 尖峰；预加载后读秒时只剩一次 PlaySound 调用。
	static void WarmupVoice() {
#ifdef _WIN32
		static std::once_flag once;
		std::call_once(once, []() {
			if(Cfg().voice <= 0)
				return;
			std::thread([]() {
				auto& clips = Clips();
				for(int i = 0; i <= 99; ++i) {
					{
						std::lock_guard<std::mutex> lk(AudioMutex());
						if(clips[static_cast<size_t>(i)].loaded)
							continue;
					}
					wchar_t path[600];
					if(!ClipPath(i, path, 600))
						break;
					std::vector<unsigned char> buf = LoadWav(path, Cfg().volume);
					std::lock_guard<std::mutex> lk(AudioMutex());
					if(!clips[static_cast<size_t>(i)].loaded) {
						clips[static_cast<size_t>(i)].bytes = std::move(buf);
						clips[static_cast<size_t>(i)].loaded = true;
					}
				}
			}).detach();
		});
#endif
	}

	// 异步播放预合成语音。主线程只做「取缓存 + PlaySound(SND_ASYNC)」，
	// 不创建 COM 对象、不做 TTS 合成、不等待播放完成。
	static void Speak(int left) {
#ifdef _WIN32
		if(left < 0 || left > 99 || Cfg().voice <= 0)
			return;
		WarmupVoice(); // 兜底：即使外部没预热，也会后台补齐
		wchar_t path[600];
		if(!ClipPath(left, path, 600))
			return;
		std::lock_guard<std::mutex> lk(AudioMutex());
		Clip& clip = Clips()[static_cast<size_t>(left)];
		if(!clip.loaded) { // 后台尚未加载到这一条时，同步兜底
			clip.bytes = LoadWav(path, Cfg().volume);
			clip.loaded = true;
		}
		BOOL ok = FALSE;
		if(!clip.bytes.empty())
			ok = PlaySoundW(reinterpret_cast<LPCWSTR>(clip.bytes.data()), nullptr,
				SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
		if(!ok)
			PlaySoundW(path, nullptr, SND_FILENAME | SND_ASYNC | SND_NODEFAULT);
#else
		(void)left;
#endif
	}

private:
	struct State {
		bool has_anchor{ false };
		bool visible{ false };
		bool new_round{ false };
		int server_left{ 0 };
		int anchor_left{ 0 };
		long long anchor_ms{ 0 };
		int last_left{ -1 };
		int spoken_left{ -1 };
	};
	struct Clip {
		bool loaded{ false };
		std::vector<unsigned char> bytes; // SND_MEMORY 要求内存在播放期间有效，常驻缓存
	};

	static State& Get() {
		static State s;
		return s;
	}
	static std::mutex& Mutex() {
		static std::mutex m;
		return m;
	}
	static std::mutex& AudioMutex() {
		static std::mutex m;
		return m;
	}
	static std::vector<Clip>& Clips() {
		static std::vector<Clip> c(100);
		return c;
	}

	static bool ClipPath(int left, wchar_t* out, size_t cap) {
		const std::wstring& dir = VoiceDir();
		if(dir.empty())
			return false;
		std::swprintf(out, cap, L"%ls%02d.wav", dir.c_str(), left);
		return true;
	}

	// 语音目录：优先 exe 同目录，其次 ./ 与 ../（兼容不同工作目录启动）
	static const std::wstring& VoiceDir() {
		static std::wstring dir = []() -> std::wstring {
			std::wstring candidates[3];
			wchar_t mod[1024]{};
			const DWORD n = GetModuleFileNameW(nullptr, mod, 1024);
			if(n > 0 && n < 1024) {
				std::wstring exe(mod, n);
				const size_t p = exe.find_last_of(L"\\/");
				if(p != std::wstring::npos)
					candidates[0] = exe.substr(0, p + 1) + L"timer_voice\\";
			}
			candidates[1] = L".\\timer_voice\\";
			candidates[2] = L"..\\timer_voice\\";
			for(const auto& c : candidates) {
				if(c.empty()) continue;
				const std::wstring probe = c + L"30.wav";
				if(GetFileAttributesW(probe.c_str()) != INVALID_FILE_ATTRIBUTES)
					return c;
			}
			return std::wstring();
		}();
		return dir;
	}

	static unsigned short RD16(const unsigned char* p) {
		unsigned short v = 0;
		std::memcpy(&v, p, 2);
		return v;
	}
	static unsigned int RD32(const unsigned char* p) {
		unsigned int v = 0;
		std::memcpy(&v, p, 4);
		return v;
	}

	// 读入 WAV 到内存；若是 16-bit PCM，按配置音量缩放采样（不改动文件）。
	static std::vector<unsigned char> LoadWav(const wchar_t* path, int volume) {
		std::vector<unsigned char> b;
		FILE* fp = nullptr;
		if(_wfopen_s(&fp, path, L"rb") != 0 || !fp)
			return b;
		std::fseek(fp, 0, SEEK_END);
		const long sz = std::ftell(fp);
		std::fseek(fp, 0, SEEK_SET);
		if(sz < 44 || sz > 4 * 1024 * 1024) {
			std::fclose(fp);
			return b;
		}
		b.resize(static_cast<size_t>(sz));
		if(std::fread(b.data(), 1, b.size(), fp) != b.size()) {
			b.clear();
			std::fclose(fp);
			return b;
		}
		std::fclose(fp);
		if(std::memcmp(b.data(), "RIFF", 4) || std::memcmp(b.data() + 8, "WAVE", 4))
			return b;
		int bits = 0;
		size_t dataOff = 0;
		unsigned int dataSize = 0;
		size_t off = 12;
		while(off + 8 <= b.size()) {
			const unsigned char* p = b.data() + off;
			const unsigned int csz = RD32(p + 4);
			const size_t body = off + 8;
			if(body + csz > b.size())
				break;
			if(!std::memcmp(p, "fmt ", 4) && csz >= 16) {
				if(RD16(p + 8) != 1) return b; // 非 PCM，不缩放
				bits = RD16(p + 22);
			} else if(!std::memcmp(p, "data", 4)) {
				dataOff = body;
				dataSize = csz;
			}
			off = body + csz + (csz & 1);
		}
		int vol = volume;
		if(vol < 0) vol = 0;
		if(vol > 100) vol = 100;
		if(bits == 16 && dataOff && vol < 100) {
			const size_t n = (std::min)(static_cast<size_t>(dataSize), b.size() - dataOff) / 2;
			for(size_t i = 0; i < n; ++i) {
				const size_t at = dataOff + i * 2;
				short s = 0;
				std::memcpy(&s, b.data() + at, 2);
				s = static_cast<short>(static_cast<int>(s) * vol / 100);
				std::memcpy(b.data() + at, &s, 2);
			}
		}
		return b;
	}

	static TimerAlertConfig LoadCfg() {
		TimerAlertConfig c;
		const char* paths[] = { "./timer_alert.conf", "../timer_alert.conf" };
		for(const char* path : paths) {
			FILE* fp = std::fopen(path, "r");
			if(!fp)
				continue;
			char line[256];
			while(std::fgets(line, static_cast<int>(sizeof line), fp)) {
				char key[64]{};
				int val = 0;
				if(std::sscanf(line, " %63[^= ] = %d", key, &val) != 2)
					continue;
				if(!std::strcmp(key, "alert_at")) c.alert_at = val;
				else if(!std::strcmp(key, "banner")) c.banner = val;
				else if(!std::strcmp(key, "voice")) c.voice = val;
				else if(!std::strcmp(key, "speak_every")) c.speak_every = val;
				else if(!std::strcmp(key, "typewriter_ms")) c.typewriter_ms = val;
				else if(!std::strcmp(key, "volume")) c.volume = val;
				else if(!std::strcmp(key, "rate")) c.rate = val;
			}
			std::fclose(fp);
			break;
		}
		return c;
	}
};

}
