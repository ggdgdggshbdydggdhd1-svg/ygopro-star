#pragma once

// 对局开始时的时点按钮默认状态决策（header-only，便于独立单测）。
// 三态互斥：ignore_chain / always_chain / chain_when_avail。
// prefer_when_avail  ：「开局默认可用时点」(defaultchainwhenavail)
// default_show_chain ：「开局默认显示所有时点」(showchain，旧设置，优先级更低)
namespace ygo {

struct DuelChainMode {
	bool ignore_chain{};
	bool always_chain{};
	bool chain_when_avail{};
};

inline DuelChainMode ResolveDuelStartChainMode(bool prefer_when_avail, bool default_show_chain) {
	DuelChainMode m;
	if(prefer_when_avail)
		m.chain_when_avail = true;      // 「可用时点」：仅在真有可连锁时点时提示
	else if(default_show_chain)
		m.always_chain = true;          // 「显示时点」：每个时点都提示（旧行为）
	return m;
}

// 把决策同时写到状态变量和三个按钮的按下态。
// 按钮此刻可能尚未 setVisible(true)（首回合 MSG_NEW_TURN 才显示），
// 所以不能用只看可见按钮的 UpdateChainButtons()，必须直接 setPressed。
// 用模板避免在此头文件里 include game.h。
template<typename GameT>
inline void ApplyDuelStartChainMode(GameT* game, bool prefer_when_avail, bool default_show_chain) {
	const DuelChainMode m = ResolveDuelStartChainMode(prefer_when_avail, default_show_chain);
	game->ignore_chain = m.ignore_chain;
	game->always_chain = m.always_chain;
	game->chain_when_avail = m.chain_when_avail;
	game->btnChainIgnore->setPressed(m.ignore_chain);
	game->btnChainAlways->setPressed(m.always_chain);
	game->btnChainWhenAvail->setPressed(m.chain_when_avail);
}

} // namespace ygo
