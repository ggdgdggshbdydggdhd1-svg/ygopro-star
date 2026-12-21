#pragma once

// 自动猜拳 v3：决策模型（header-only，不依赖游戏，可独立编译测试）
//
// 语义（与协议一致）：1=剪刀 2=石头 3=布；1 克 3、2 克 1、3 克 2。
//
// 模型分四层：
//   1. 池先验  —— 全体对手的手势分布。这一步现在是 6 条不同半衰期的先验按命中率
//      在线加权（Hedge），不再是一条固定半衰期的先验：实测最优遗忘速度本身在变，
//      14 天在留出段 +0.072、1 天 +0.169，但 6 段独立复制里短半衰期只赢 3 段。
//      固定值赌不中，加权组合才能既跟上漂移又不崩。
//   2. 个体层  —— 该对手自己的计数，用 kappa 个"池比例伪计数"收缩到池先验，
//      样本少时自动退回池层，不会拿 1~2 个样本当习惯。
//   3. 平局层  —— 平局续投时，对手以 rho 的概率重复上一手（这是唯一在控制边际
//      分布之后仍然成立的序列效应）。把下一手的分布改成"混合分布"再取反制。
//   4. 专家层  —— 第 1 层那 6 条先验的权重，每投按对数损失做乘法权重更新。
//
// 决策目标：最大化 P(胜) - P(负)。平局只是重投，不改变权益，所以目标里权重为 0。
//
// 随机化：eps 比例的场合均匀乱出。作用不是提高期望，而是让"我方最常出的那一手"
// 不固定，避免被同一个对手跨局针对。

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>

namespace ygo {
namespace rps {

// 1 克 3、2 克 1、3 克 2
inline int Beats(int hand) {
	static const int table[4] = { 0, 3, 1, 2 };
	return (hand >= 1 && hand <= 3) ? table[hand] : 0;
}

// 克制 hand 的那一手
inline int BeatenBy(int hand) {
	static const int table[4] = { 0, 2, 3, 1 };
	return (hand >= 1 && hand <= 3) ? table[hand] : 0;
}

// 带指数遗忘的计数器。读的时候才乘衰减因子，写的时候才落地，
// 所以 const 查询不需要 mutable。
struct DecayedCounts {
	double c[4]{ 0.0, 0.0, 0.0, 0.0 };
	long long last{ 0 };

	double Weight(double lambda, long long now) const {
		if(lambda <= 0.0 || last == 0)
			return 1.0;
		if(now <= last)
			return 1.0; // 时间倒退（加载早期数据）时不放大
		return std::exp(-lambda * static_cast<double>(now - last));
	}

	void Add(double lambda, long long now, int move) {
		if(move < 1 || move > 3)
			return;
		if(lambda > 0.0 && last != 0 && now > last) {
			const double f = std::exp(-lambda * static_cast<double>(now - last));
			for(int i = 1; i <= 3; ++i)
				c[i] *= f;
		}
		if(now > last)
			last = now;
		c[move] += 1.0;
	}

	double Total(double lambda, long long now) const {
		const double w = Weight(lambda, now);
		return (c[1] + c[2] + c[3]) * w;
	}
};

// 平局续投的重复率：Beta(a,b)，同样带遗忘
struct DecayedBeta {
	double a{ 2.0 };
	double b{ 4.0 };
	long long last{ 0 };

	void Add(double lambda, long long now, bool repeated) {
		if(lambda > 0.0 && last != 0 && now > last) {
			const double f = std::exp(-lambda * static_cast<double>(now - last));
			a = 1.0 + (a - 1.0) * f;
			b = 1.0 + (b - 1.0) * f;
		}
		if(now > last)
			last = now;
		if(repeated)
			a += 1.0;
		else
			b += 1.0;
	}

	double Mean(double lambda, long long now) const {
		double wa = a, wb = b;
		if(lambda > 0.0 && last != 0 && now > last) {
			const double f = std::exp(-lambda * static_cast<double>(now - last));
			wa = 1.0 + (a - 1.0) * f;
			wb = 1.0 + (b - 1.0) * f;
		}
		return wa / (wa + wb);
	}
};

class Model {
public:
	// 多专家池先验。对手手势分布几天一变（实测 11-11 石头 0.75、11-18 掉到 0.24），
	// 单一固定半衰期必然滞后：14 天在留出段 +0.072，1 天 +0.169，但 6 段独立复制里
	// 短半衰期只赢 3 段——最优遗忘速度本身在变，固定值赌不中。
	// 所以同时跑 6 条半衰期，按各自命中率在线加权（对数损失 Hedge，τ=1 时有
	// regret O(sqrt(T log K)) 保证：累计损失逼近事后最优的那条专家序列）。
	static const int kExpertCount = 6;

	struct Config {
		double half_life_days{ 14.0 };
		double kappa{ 1.0 };       // 个体层收缩强度（等效池伪计数）
		double repeat_rho{ 1.0 };  // 平局重复证据的折扣系数
		double eps{ 0.0 };         // 均匀乱出比例（实测为负收益，默认关闭）
		bool hedge{ true };        // 多专家池先验；false = 只用 half_life_days 那一条
		double hedge_tau{ 1.0 };   // 权重更新温度，1.0 = 纯对数损失 Hedge
	};

private:
	struct Expert {
		DecayedCounts counts;
		double lambda{ 0.0 };
		double log_weight{ 0.0 };
	};

public:
	void Configure(const Config& cfg) {
		cfg_ = cfg;
		// kappa=0 会让个体层失去收缩对象：观测权重被遗忘因子缩到 0 之后，
		// 归一化又把频率还原成 1。给一个下限，遗忘才真的往回退。
		if(cfg_.kappa < 0.25) cfg_.kappa = 0.25;
		if(cfg_.kappa > 64.0) cfg_.kappa = 64.0;
		if(cfg_.hedge_tau < 0.0) cfg_.hedge_tau = 0.0;
		if(cfg_.hedge_tau > 4.0) cfg_.hedge_tau = 4.0;
		lambda_ = cfg.half_life_days > 0.0
			? 0.6931471805599453 / (cfg.half_life_days * 86400000.0)
			: 0.0;
		static const double kExpertHalfLife[kExpertCount] =
			{ 0.0, 0.5, 1.0, 2.0, 5.0, 14.0 };
		for(int i = 0; i < kExpertCount; ++i) {
			experts_[i].counts = DecayedCounts{};
			experts_[i].log_weight = 0.0;
			experts_[i].lambda = kExpertHalfLife[i] > 0.0
				? 0.6931471805599453 / (kExpertHalfLife[i] * 86400000.0)
				: 0.0;
		}
	}

	const Config& GetConfig() const { return cfg_; }

	// 某个对手的档案快照，只用于界面显示，不参与决策。
	//
	// 为什么要有它：全量归因显示净胜的 89% 来自 3 个可预测的对手，
	// 而"这个人值不值得多打"这件事，模型在进房那一刻就已经知道了。
	// 不显示出来，信息只能事后从 csv 里挖。
	struct Profile {
		bool known{ false };          // 有没有见过此人（>=1 投）
		double throws{ 0.0 };         // 衰减后的有效样本量
		double p[4]{ 0.0, 0.0, 0.0, 0.0 }; // 他下一手的分布（不含平局层）
		int best{ 1 };                // 我们该出的手
		double win{ 0.0 };            // 出 best 时的 P(胜)
		double loss{ 0.0 };           // 出 best 时的 P(负)
	};

	Profile Describe(long long now_ms, unsigned long long opp) const {
		Profile out;
		if(!opp)
			return out;
		double p[4];
		Distribution(now_ms, opp, 0, p);   // 不带平局层：进场时还没有上一手
		auto it = per_opponent_.find(opp);
		if(it != per_opponent_.end()) {
			const double w = it->second.Weight(lambda_, now_ms);
			out.throws = (it->second.c[1] + it->second.c[2] + it->second.c[3]) * w;
		}
		out.known = out.throws >= 1.0;
		for(int i = 1; i <= 3; ++i)
			out.p[i] = p[i];
		double best_score = -9.0;
		for(int m = 1; m <= 3; ++m) {
			const double score = p[Beats(m)] - p[BeatenBy(m)];
			if(score > best_score + 1e-12) {
				best_score = score;
				out.best = m;
				out.win = p[Beats(m)];
				out.loss = p[BeatenBy(m)];
			}
		}
		return out;
	}

	void Reset() {
		pool_ = DecayedCounts{};
		repeat_ = DecayedBeta{};
		per_opponent_.clear();
		for(int i = 0; i < kExpertCount; ++i) {
			experts_[i].counts = DecayedCounts{};
			experts_[i].log_weight = 0.0;
		}
	}

	// 见过一投。opp 为 0 表示不归属任何对手（只进池层）。
	//
	// to_pool=false 用于观战语料：观战房间里的人不是"我会遇到的对手"，
	// 把他们的手势并进池先验等于用另一个总体的分布给我方先验，样本越多偏差越大。
	// 观战数据仍然进个体层（那正是它的价值：遇到同一个人时已经有档案），
	// 也仍然进平局重复率（重复倾向是跨人群的人类行为，不是某个群体的特征）。
	void Observe(long long now_ms, unsigned long long opp, int move, int tie_prev,
				 bool to_pool = true) {
		if(move < 1 || move > 3)
			return;
		if(to_pool) {
			// 先按「更新前」的分布结算各专家的似然，再记账——顺序反了会偷看答案
			if(cfg_.hedge && cfg_.hedge_tau > 0.0)
				UpdateWeights(now_ms, move);
			pool_.Add(lambda_, now_ms, move);
			for(int i = 0; i < kExpertCount; ++i)
				experts_[i].counts.Add(experts_[i].lambda, now_ms, move);
		}
		if(opp) {
			if(per_opponent_.size() >= 4096 && !per_opponent_.count(opp))
				EvictOne();
			per_opponent_[opp].Add(lambda_, now_ms, move);
		}
		if(tie_prev >= 1 && tie_prev <= 3)
			repeat_.Add(lambda_, now_ms, move == tie_prev);
	}

	// 池层后验：Laplace(1,1,1) 起步，避免零样本时除零
	void PoolDistribution(long long now_ms, double out[4]) const {
		if(!cfg_.hedge) {
			const double w = pool_.Weight(lambda_, now_ms);
			double total = 3.0;
			for(int i = 1; i <= 3; ++i) {
				out[i] = 1.0 + pool_.c[i] * w;
				total += pool_.c[i] * w;
			}
			for(int i = 1; i <= 3; ++i)
				out[i] /= total;
			out[0] = 0.0;
			return;
		}
		// 权重用 log-sum-exp 归一化：跑够几百投之后 exp 会下溢成 0
		double mx = experts_[0].log_weight;
		for(int i = 1; i < kExpertCount; ++i)
			if(experts_[i].log_weight > mx)
				mx = experts_[i].log_weight;
		double share[kExpertCount];
		double tot = 0.0;
		for(int i = 0; i < kExpertCount; ++i) {
			share[i] = std::exp(experts_[i].log_weight - mx);
			tot += share[i];
		}
		if(!(tot > 0.0)) {
			for(int i = 0; i < kExpertCount; ++i)
				share[i] = 1.0;
			tot = static_cast<double>(kExpertCount);
		}
		for(int m = 1; m <= 3; ++m)
			out[m] = 0.0;
		for(int i = 0; i < kExpertCount; ++i) {
			const Expert& e = experts_[i];
			const double f = e.counts.Weight(e.lambda, now_ms);
			double alpha[4];
			double total = 3.0;
			for(int m = 1; m <= 3; ++m) {
				alpha[m] = 1.0 + e.counts.c[m] * f;
				total += e.counts.c[m] * f;
			}
			const double w = share[i] / tot;
			for(int m = 1; m <= 3; ++m)
				out[m] += w * alpha[m] / total;
		}
		out[0] = 0.0;
	}

	// 各专家的当前权重（归一化后，和为 1）。诊断用，不进决策。
	void ExpertWeights(double out[kExpertCount]) const {
		double mx = experts_[0].log_weight;
		for(int i = 1; i < kExpertCount; ++i)
			if(experts_[i].log_weight > mx)
				mx = experts_[i].log_weight;
		double tot = 0.0;
		for(int i = 0; i < kExpertCount; ++i) {
			out[i] = std::exp(experts_[i].log_weight - mx);
			tot += out[i];
		}
		if(tot > 0.0)
			for(int i = 0; i < kExpertCount; ++i)
				out[i] /= tot;
	}

	// 下一投的预测分布（个体 + 平局混合之后）
	void Distribution(long long now_ms, unsigned long long opp, int tie_prev,
					  double out[4]) const {
		PoolDistribution(now_ms, out);
		if(opp) {
			auto it = per_opponent_.find(opp);
			const double w = it != per_opponent_.end()
				? it->second.Weight(lambda_, now_ms) : 0.0;
			double alpha[4];
			double total = 0.0;
			for(int i = 1; i <= 3; ++i) {
				const double seen = it != per_opponent_.end() ? it->second.c[i] * w : 0.0;
				alpha[i] = cfg_.kappa * out[i] + seen + 1e-3;
				total += alpha[i];
			}
			for(int i = 1; i <= 3; ++i)
				out[i] = alpha[i] / total;
		}
		if(tie_prev >= 1 && tie_prev <= 3 && cfg_.repeat_rho > 0.0) {
			double rho = repeat_.Mean(lambda_, now_ms) * cfg_.repeat_rho;
			if(rho < 0.0) rho = 0.0;
			if(rho > 0.95) rho = 0.95;
			for(int i = 1; i <= 3; ++i)
				out[i] *= (1.0 - rho);
			out[tie_prev] += rho;
		}
	}

	// 决策。u_eps 决定是否乱出，u_move 决定乱出哪一手（都由调用方给主线程 RNG）。
	int Decide(long long now_ms, unsigned long long opp, int tie_prev,
			   double u_eps, double u_move) const {
		if(cfg_.eps > 0.0 && u_eps < cfg_.eps) {
			int hand = static_cast<int>(u_move * 3.0);
			if(hand < 0) hand = 0;
			if(hand > 2) hand = 2;
			return hand + 1;
		}
		double p[4];
		Distribution(now_ms, opp, tie_prev, p);
		int best = 1;
		double best_score = -9.0;
		for(int m = 1; m <= 3; ++m) {
			const double score = p[Beats(m)] - p[BeatenBy(m)];
			if(score > best_score + 1e-12) {
				best_score = score;
				best = m;
			}
		}
		return best;
	}

	double RepeatProbability(long long now_ms) const { return repeat_.Mean(lambda_, now_ms); }
	std::size_t OpponentCount() const { return per_opponent_.size(); }
	double PoolTotal(long long now_ms) const { return pool_.Total(lambda_, now_ms); }

private:
	// 对数损失的乘法权重。每投按「该专家给实际这一手多少概率」加 log 权重，
	// 之后整体平移到最大值 0，防止 log 权重无界增长。
	void UpdateWeights(long long now_ms, int move) {
		for(int i = 0; i < kExpertCount; ++i) {
			Expert& e = experts_[i];
			const double f = e.counts.Weight(e.lambda, now_ms);
			double total = 3.0;
			for(int m = 1; m <= 3; ++m)
				total += e.counts.c[m] * f;
			double like = (1.0 + e.counts.c[move] * f) / total;
			if(like < 1e-6) like = 1e-6;
			e.log_weight += cfg_.hedge_tau * std::log(like);
		}
		double mx = experts_[0].log_weight;
		for(int i = 1; i < kExpertCount; ++i)
			if(experts_[i].log_weight > mx)
				mx = experts_[i].log_weight;
		for(int i = 0; i < kExpertCount; ++i)
			experts_[i].log_weight -= mx;
	}

	void EvictOne() {
		// 只丢一个最久没见过的：等价于 LRU，避免无界增长
		auto victim = per_opponent_.begin();
		for(auto it = per_opponent_.begin(); it != per_opponent_.end(); ++it)
			if(it->second.last < victim->second.last)
				victim = it;
		per_opponent_.erase(victim);
	}

	Config cfg_{};
	double lambda_{ 0.0 };
	DecayedCounts pool_{};
	DecayedBeta repeat_{};
	std::map<unsigned long long, DecayedCounts> per_opponent_;
	Expert experts_[kExpertCount]{};
};

} // namespace rps
} // namespace ygo
