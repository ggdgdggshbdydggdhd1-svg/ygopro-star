#pragma once
#include "mcl_design_tokens.h"

// Included only by the Windows native menu renderer.
namespace ygo { namespace stars {
namespace ds = ygo::mcl::ds;
using R = irr::core::recti;
using C = irr::video::SColor;
using Element = irr::gui::IGUIElement;
using Tabs = irr::gui::IGUITabControl;
struct Geometry {
	int x, y, w, h, split, left, gap, pad, body, step;
	Tabs* tabs;
} static p{};
static void place(Element* e,int l,int t,int r,int b) {
	e->setRelativePosition(R(l,t,r,b));
}
static R area(int l,int t,int r,int b) { return R(l+p.x,t+p.y,r+p.x,b+p.y); }
static void panel(int l,int t,int r,int b,C fill=C(222,11,28,46),int rad=9) {
	ds::DrawRoundedRect(mainGame->driver,area(l,t,r,b),fill,rad);
}
static void label(const std::wstring& str,int x,int y,int w,int h,C color,bool title=false,bool right=false) {
	auto* f = title && mainGame->mclDisplayFont ? mainGame->mclDisplayFont : mainGame->guiFont;
	if(!f || w<=0 || str.empty()) return;
	auto clip=area(x,y,x+w,y+h);
	auto box=clip;
	int width=(int)f->getDimension(str.c_str()).Width;
	if(title && width>w) {
		std::wstring shortName=str;
		while(!shortName.empty() && (int)f->getDimension((shortName+L"…").c_str()).Width>w) shortName.pop_back();
		f->draw(irr::core::stringw((shortName+L"…").c_str()),box,color,false,true,&clip);
		return;
	}
	if(right && width<w) box.UpperLeftCorner.X+=w-width;
	f->draw(irr::core::stringw(str.c_str()),box,color,false,true,&clip);
}
static void hero(R r) {
	ds::DrawRoundedRect(mainGame->driver,r,C(165,7,21,38),12);
}
}}

#include "network_pages.h"

namespace ygo { namespace stars {
static void layout(int sw,int sh) {
	auto* g=mainGame;
	if(!g->wSinglePlay || !g->wHostPrepare || !g->lstSinglePlayList || sw<1 || sh<1) return;
	const int W=std::min(1120,std::max(sw-32 < 900 ? sw-32 : 900,sw*84/100));
	const int H=std::min(704,std::max(sh-20 < 566 ? sh-20 : 566,sh*83/100));
	const int a=W<850?16:26, gap=W<850?12:20;
	const int l=W*42/100, s=l+gap;
	const int body=H-94, step=mcl::ui::ClampInt((body-172)/6,29,44);
	auto* tabs=static_cast<Tabs*>(g->lstSinglePlayList->getParent()->getParent());
	p={(sw-W)/2,(sh-H)/2,W,H,s,l,gap,a,body,step,tabs};
	for(auto* win:{g->wSinglePlay,g->wHostPrepare}){
		win->setDrawBackground(false);
		win->setDrawTitlebar(false);
		win->setDraggable(false);
		win->setRelativePosition(area(0,0,W,H));
	}
	place(tabs,0,56,W,H);
	tabs->setTabHeight(36);
	tabs->setTabExtraWidth(42);
	for(auto* list:{g->lstBotList,g->lstSinglePlayList}) if(list) {
		list->setDrawBackground(false);
		list->setItemHeight(mcl::ui::ClampInt((body-84)/12,29,40));
		place(list,18,66,l-14,body-16);
	}
	const int x=s+a, end=W-a, mid=x+(end-x)*39/100;
	const int foot=body-a, button=std::min(44,step+3);
	auto actions=[&](Element* back,Element* play) {
		place(back,end-238,foot-button,end-146,foot);
		place(play,end-134,foot-button,end,foot);
	};
	if(g->lstBotList) {
		const int row=body-94-4*step;
		const int ht=step-5;
		place(g->stBotInfo,x,92,end,row-step-8);
		place(g->cbBotDeckCategory,x,row-step,mid-6,row-step+ht);
		place(g->cbBotDeck,mid+5,row-step,end,row-step+ht);
		place(g->cbBotRule,mid,row,end,row+ht);
		int i=1;
		for(auto* c:{g->chkBotHand,g->chkBotNoCheckDeck,g->chkBotNoShuffleDeck}){
			place(c,x,row+i*step,end,row+(i+1)*step);
			++i;
		}
		actions(g->btnBotCancel,g->btnStartBot);
		g->btnBotCancel->setText(L"返回");
		g->btnStartBot->setText(L"开始对战");
	}
	place(g->stSinglePlayInfo,x,94,end,body-158);
	place(g->chkSinglePlayReturnDeckTop,x,body-146,end,body-102);
	actions(g->btnSinglePlayCancel,g->btnLoadSinglePlay);
	g->btnSinglePlayCancel->setText(L"返回");
	g->btnLoadSinglePlay->setText(L"挑战残局");

	const int d=W*58/100, r=d-a;
	g->stHostPrepRule->setVisible(false);
	place(g->stHostPrepOB,a+226,78,r,116);
	g->stHostPrepOB->setTextAlignment(irr::gui::EGUIA_LOWERRIGHT,irr::gui::EGUIA_CENTER);
	g->btnHostPrepDuelist->setText(L"加入决斗");
	g->btnHostPrepOB->setText(L"转为观战");
	place(g->btnHostPrepDuelist,a,78,a+102,116);
	place(g->btnHostPrepOB,a+112,78,a+214,116);
	const int y=H-114;
	place(g->cbCategorySelect,a,y,d*40/100-6,y+38);
	place(g->cbDeckSelect,d*40/100+6,y,r,y+38);
	
	place(g->btnHostPrepStart,W-140,H-42,W,H);
	place(g->btnHostPrepCancel,0,H-42,110,H);
	place(g->btnRoomRps,122,H-42,248,H);
	place(g->btnRoomOrder,260,H-42,386,H);
	g->btnHostPrepCancel->setText(L"退出房间");
	g->btnHostPrepStart->setText(L"开始决斗");
	for(int i=0;i<4;++i) {
		g->stHostPrepDuelist[i]->setDrawBorder(false);
		g->stHostPrepDuelist[i]->setTextAlignment(irr::gui::EGUIA_UPPERLEFT,irr::gui::EGUIA_CENTER);
		g->btnHostPrepKick[i]->setText(L"×");
		g->btnHostPrepKick[i]->setToolTipText(L"移出房间");
	}
	networkLayout();
}
static void single() {
	auto* g=mainGame;
	const int l=p.left, s=p.split, y=94, a=p.pad, end=p.w-a;
	const bool bot=g->lstBotList && p.tabs->getActiveTab()==0;
	auto* list=bot?g->lstBotList:g->lstSinglePlayList;
	panel(0,y+12,l,p.h);
	// Allow the planet to show through the quiet corner of the page.
	int top=bot ? p.h-94-4*p.step : p.h-143;
	int cut=top-(bot && g->cbBotDeck->isVisible()?p.step:0)-16;
	C lower(226,12,31,49);
	g->driver->draw2DRectangle(area(s,y+12,p.w,cut),C(193,8,23,39),C(98,6,18,31),lower,lower);
	panel(s,cut,p.w,p.h,lower,0);
	label(bot?L"选择对手":L"选择残局",a,y+20,l-2*a,40,ds::kInkSecondary);
	label(std::to_wstring(list->getItemCount())+(bot?L" 位对手":L" 个残局"),a,y+20,l-2*a,40,ds::kAccent,false,true);
	const auto idx=list->getSelected();
	const wchar_t* name=idx<0?(bot?L"选择对手":L"残局详情"):list->getListItem(idx);
	const int x=s+a;
	if(name) label(name,x,y+32,end-x,48,ds::kInkPrimary,true);
	if(bot) {
		
		label(L"决斗规则",x,top,(end-x)*39/100,p.step-5,ds::kInkSecondary);
	}
	if(!bot && idx<0) label(list->getItemCount()?L"选择左侧的残局，查看挑战说明。":L"没有找到可用的残局脚本。",x,y+94,end-x,30,ds::kInkSecondary);
	panel(x,p.h-87,end,p.h-86,ds::kDivider,0);
}
static void rules(int x,int end) {
	static std::wstring prev;
	static std::vector<std::pair<std::wstring,std::wstring>> rows;
	auto* raw=mainGame->stHostPrepRule->getText();
	if(raw && prev!=raw) {
		prev=raw; rows.clear();
		std::wistringstream stream(prev);
		std::wstring line;
		while(std::getline(stream,line)) {
			auto j=line.find_first_of(L":：");
			if(j!=std::wstring::npos) {
				auto first=line.find_first_not_of(L" \t",j+1);
				rows.emplace_back(line.substr(0,j),first==std::wstring::npos?L"":line.substr(first));
			} else rows.emplace_back(L"",!line.empty() && line[0]==L'*'?line.substr(1):line);
		}
	}
	int y=135;
	int dy=std::min(55,(p.h-y-73)/std::max(1,(int)rows.size()));
	for(auto& item:rows) {
		if(item.first.empty()) {
			if(item.second.empty()) panel(x,y+dy/2,end,y+dy/2+1,ds::kDivider,0);
			else label(item.second,x,y,end-x,dy,ds::kAccent);
		} else {
			label(item.first,x,y,100,dy,ds::kInkSecondary);
			label(item.second,x+100,y,end-x-100,dy,ds::kInkPrimary,false,true);
		}
		y+=dy;
	}
}
static void room() {
	auto* g=mainGame;
	const int d=p.w*58/100, a=p.pad, r=d-a, h=p.h, x=d+p.gap+a;
	panel(0,60,d,h-56);
	panel(d+p.gap,60,p.w,h-56,C(218,12,31,49));
	label(L"房间规则",x,78,p.w-x-a,38,ds::kAccent);
	rules(x,p.w-a);
	const int edge=p.w-(g->btnHostPrepStart->isVisible()?154:0);
	for(auto* b:{g->btnHostPrepReady,g->btnHostPrepNotReady})
		if(b->getRelativePosition().LowerRightCorner!=irr::core::position2di(edge,h)) place(b,edge-140,h-42,edge,h);
	int n=g->stHostPrepDuelist[2]->isVisible()?4:2;
	int pitch=(h-306)/n, ht=std::min(96,pitch-(n==2?32:6));
	if(n==2 && ht>30) {
		const int center=132+pitch, mid=d/2;
		panel(a+18,center,mid-30,center+1,ds::kBorderStrong,0);
		panel(mid+30,center,r-18,center+1,ds::kBorderStrong,0);
		const wchar_t* vs=L"VS";
		int width=g->guiFont->getDimension(vs).Width;
		label(vs,mid-width/2,center-14,width+3,28,ds::kAccent);
	}
	for(int i=0;i<n;++i) {
		auto* name=g->stHostPrepDuelist[i];
		auto* ready=g->chkHostPrepReady[i];
		int m=132+i*pitch+pitch/2;
		if(n==2) m+=(i==0?1:-1)*std::max(0,(pitch-ht-50)/2);
		const bool occupied=name->getText() && *name->getText();
		bool ok=ready->isChecked();
		panel(a,m-ht/2,r,m+ht/2,ok?C(183,18,68,79):C(172,26,55,76),6);
		if(ok) panel(a,m-ht/2+6,a+3,m+ht/2-6,ds::kAccent,1);
		label(std::wstring(n==2?(i==0?L"P1":L"P2"):(i<2?L"A":L"B"))+(n==2?L"":std::to_wstring(1+i%2)),a+14,m-18,32,36,ds::kAccent);
		if(!occupied) label(L"等待加入",a+54,m-18,r-a-185,36,ds::kInkMuted);
		if(occupied) label(ok?L"已准备":L"未准备",r-101,m-18,60,36,ok?ds::kAccent:ds::kInkSecondary);
		if(name->getRelativePosition().getCenter().Y!=m || name->getRelativePosition().LowerRightCorner.X!=r-134) {
			place(name,a+54,m-18,r-134,m+18);
			place(ready,r-128,m-14,r-104,m+14);
			place(g->btnHostPrepKick[i],r-42,m-15,r-12,m+15);
		}
	}
	label(L"出战卡组",a,h-154,d-a*2,32,ds::kInkSecondary);
}
static void drawSky(int w,int h,int opacity=255) {
	auto* g=mainGame;
	auto* d=g->driver;
	static auto* sky=[]()->irr::video::ITexture* {
		HRSRC res=FindResourceW(nullptr,MAKEINTRESOURCEW(420),MAKEINTRESOURCEW(10));
		if(!res) return nullptr;
		auto* data=LockResource(LoadResource(nullptr,res));
		if(!data) return nullptr;
		auto* f=mainGame->device->getFileSystem()->createMemoryReadFile(data,SizeofResource(nullptr,res),"orbit.png",false);
		if(!f) return nullptr;
		auto* t=mainGame->driver->getTexture(f);
		f->drop();
		return t;
	}();
	if(sky && w>0 && h>0) {
		const auto dim=sky->getOriginalSize();
		int sw=dim.Width,sh=dim.Height;
		int cw=std::min(sw,sh*w/h),ch=std::min(sh,sw*h/w),xx=(sw-cw)*2/3;
		C tint(opacity,255,255,255);
		C colors[4]={tint,tint,tint,tint};
		d->draw2DImage(sky,R(0,0,w,h),R(xx,0,xx+cw,ch),nullptr,opacity==255?nullptr:colors,opacity!=255);
	} else d->draw2DRectangle(C(opacity,8,21,35),R(0,0,w,h));
}
static void backdrop(int w,int h) {
	auto* g=mainGame;
	auto* d=g->driver;
	drawSky(w,h);
	if(!p.tabs) return;
	const bool solo=pageUp(g->wSinglePlay);
	const bool prep=!solo && pageUp(g->wHostPrepare);
	const wchar_t* title=solo?L"单人模式":(prep?L"决斗准备":networkTitle());
	if(!title) return;
	d->draw2DRectangle(C(48,4,15,31),R(0,0,w,h));
	panel(0,10,4,38,ds::kAccent,2);
	label(title,18,0,p.w-18,48,ds::kInkPrimary,true);
	if(solo) single();
	else if(prep) room();
	else networkDraw();
}
}}

