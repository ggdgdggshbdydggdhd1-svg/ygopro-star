#pragma once
#include "auto_rps_model.h"
#include <algorithm>

namespace ygo { namespace rps {

// Each call to Observe first scores the forecasts made WITHOUT this observation.
// No dependency on game state, network timing, player names or GUI.
class AdaptiveModel {
	using Id = unsigned long long;
	using Time = long long;
	struct Dist {
		double p[4]{0,1./3,1./3,1./3};
	};
	enum { Base, Personal, Recent, Direction, Conditional, Alternating, K };
	struct History {
		DecayedCounts all, recent, shift, after[4], alternate;
		int last=0, before=0;
		void add(double lambda,Time t,int move) {
			all.Add(lambda,t,move);
			for(int i=1;i<=3;++i) recent.c[i]*=0.72;
			recent.Add(lambda,t,move);
			if(last) {
				shift.Add(lambda,t,1+(move-last+3)%3);
				after[last].Add(lambda,t,move);
			}
			if(before) alternate.Add(lambda,t,1+(move-before+3)%3);
			before=last;
			last=move;
		}
	};
	struct Player {
		History opening;
		DecayedCounts any, retry[4], relative;
		double score[2][K]{};
		Time updated[2]{};
	};
	Model openings_;
	Model::Config cfg_;
	double lambda_=0;
	DecayedCounts retry_[4], relative_;
	std::map<Id,Player> players_;
	static Dist posterior(const DecayedCounts& c, double w, const Dist& prior, double strength) {
		Dist d;
		const double n=(c.c[1]+c.c[2]+c.c[3])*w+strength;
		for(int i=1;i<=3;++i) d.p[i]=(c.c[i]*w+strength*prior.p[i])/n;
		return d;
	}
	static Dist rotate(const Dist& offset,int previous) {
		Dist d;
		for(int i=1;i<=3;++i) d.p[i]=offset.p[1+(i-previous+3)%3];
		return d;
	}
	static Dist blend(const Dist& a,const Dist& b,double f) {
		Dist d;
		for(int i=1;i<=3;++i) d.p[i]=(1.-f)*a.p[i]+f*b.p[i];
		return d;
	}
	double decay(Time now,Time last) const {
		return last>0 && now>last ? std::exp(-lambda_*double(now-last)):1.;
	}
	Dist forecast(Time now,const Player* player,int prev,Dist (&e)[K]) const {
		const bool retry=prev!=0;
		Dist pop;
		if(!retry) openings_.PoolDistribution(now,pop.p);
		else {
			// Estimate P(next | tied move) directly. A repeated throw already counts here.
			Dist rel=rotate(posterior(relative_,relative_.Weight(lambda_,now),Dist{},9.),prev);
			Dist conditional=posterior(retry_[prev],retry_[prev].Weight(lambda_,now),Dist{},15.);
			pop=blend(Dist{},blend(rel,conditional,.6),cfg_.repeat_rho);
		}
		e[Base]=pop;
		if(!player) return pop;
		const auto& a=*player;
		const auto& h=a.opening;
		const double k=cfg_.kappa;
		e[Personal]=posterior(a.any,a.any.Weight(lambda_,now),pop,2.*k);
		if(!retry) {
			e[Base]=posterior(h.all,h.all.Weight(lambda_,now),pop,3.*k);
			e[Recent]=posterior(h.recent,h.recent.Weight(lambda_,now),pop,k);
			e[Direction]=h.last?rotate(posterior(h.shift,h.shift.Weight(lambda_,now),Dist{},1.5),h.last):pop;
			e[Conditional]=h.last?posterior(h.after[h.last],h.after[h.last].Weight(lambda_,now),pop,1.5*k):pop;
			e[Alternating]=h.before?rotate(posterior(h.alternate,h.alternate.Weight(lambda_,now),Dist{},1.5),h.before):pop;
		} else {
			e[Recent]=posterior(a.retry[prev],a.retry[prev].Weight(lambda_,now),pop,2.*k);
			e[Direction]=rotate(posterior(a.relative,a.relative.Weight(lambda_,now),Dist{},2.),prev);
			e[Conditional]=posterior(h.all,h.all.Weight(lambda_,now),pop,5.*k);
			e[Alternating]=Dist{};
		}
		// Prior masses keep sequence models from dominating after one coincidence.
		static const double prior[2][K]={{.40,.25,.14,.08,.08,.05},{.36,.20,.17,.14,.08,.05}};
		double sum=0;
		Dist result;
		for(int j=1;j<=3;++j) result.p[j]=0;
		double f=decay(now,a.updated[retry]);
		for(int i=0;i<K;++i) {
			const double w=prior[retry][i]*std::exp(f*a.score[retry][i]);
			sum+=w;
			for(int j=1;j<=3;++j) result.p[j]+=w*e[i].p[j];
		}
		for(int j=1;j<=3;++j) result.p[j]/=sum;
		return retry ? blend(e[Personal],result,cfg_.repeat_rho) : result;
	}
public:
	using Profile=Model::Profile;
	void Configure(const Model::Config& config) {
		openings_.Reset();
		openings_.Configure(config);
		cfg_=openings_.GetConfig();
		cfg_.repeat_rho=std::max(0.,std::min(1.,cfg_.repeat_rho));
		lambda_=cfg_.half_life_days>0 ? .6931471805599453/(86400000.*cfg_.half_life_days):0.;
		players_.clear();
		relative_=DecayedCounts{};
		for(auto& c:retry_) c=DecayedCounts{};
	}
	void Observe(Time now,Id opp,int move,int prev,bool pool=true) {
		if(move<1 || move>3 || now<=0) return;
		if(prev<1 || prev>3) prev=0;
		if(opp) {
			if(players_.size()>=4096 && !players_.count(opp)) {
				auto victim=players_.begin();
				for(auto it=players_.begin();it!=players_.end();++it)
					if(it->second.any.last<victim->second.any.last) victim=it;
				players_.erase(victim);
			}
			Player& a=players_[opp];
			Dist e[K];
			forecast(now,&a,prev,e);
			const int b=prev!=0;
			double peak=-1e20;
			double f=.93*decay(now,a.updated[b]);
			for(int i=0;i<K;++i) {
				double& s=a.score[b][i];
				s=f*s+std::log(std::max(e[i].p[move],1e-8));
				peak=std::max(peak,s);
			}
			for(double& s:a.score[b]) s=std::max(-6.,s-peak);
			a.updated[b]=std::max(now,a.updated[b]);
			a.any.Add(lambda_,now,move);
			if(prev) {
				a.retry[prev].Add(lambda_,now,move);
				a.relative.Add(lambda_,now,1+(move-prev+3)%3);
			} else a.opening.add(lambda_,now,move);
		}
		if(!pool) return;
		if(prev) {
			retry_[prev].Add(lambda_,now,move);
			relative_.Add(lambda_,now,1+(move-prev+3)%3);
		} else openings_.Observe(now,0,move,0,true);
	}
	void Distribution(Time now,Id opp,int prev,double out[4]) const {
		if(prev<1 || prev>3) prev=0;
		auto it=players_.find(opp);
		Dist experts[K];
		auto d=forecast(now,it==players_.end()?nullptr:&it->second,prev,experts);
		for(int i=0;i<4;++i) out[i]=d.p[i];
	}
	Profile Describe(Time now,Id opp,int prev=0) const {
		Profile p;
		auto it=players_.find(opp);
		if(it!=players_.end()) p.throws=it->second.any.Total(lambda_,now);
		p.known=p.throws>=.5;
		Distribution(now,opp,prev,p.p);
		double best=-2.;
		for(int m=1;m<=3;++m) {
			double win=p.p[Beats(m)],loss=p.p[BeatenBy(m)];
			if(win-loss>best+1e-12) {best=win-loss;p.best=m;p.win=win;p.loss=loss;}
		}
		return p;
	}
	// Return our randomized policy as well as a sampler, for exact offline scoring.
	void Policy(Time now,Id opp,int prev,double q[4]) const {
		double p[4]; Distribution(now,opp,prev,p);
		double top=-2.;
		for(int i=1;i<=3;++i) {
			q[i]=p[Beats(i)]-p[BeatenBy(i)];
			top=std::max(top,q[i]);
		}
		double total=0;
		const double temp=top<.08?.048:.018;
		for(int i=1;i<=3;++i) {q[i]=std::exp((q[i]-top)/temp);total+=q[i];}
		for(int i=1;i<=3;++i) q[i]/=total;
		q[0]=0;
	}
	int Decide(Time now,Id opp,int prev,double u_eps,double u_move) const {
		if(u_eps<cfg_.eps) return std::max(1,std::min(3,1+int(u_move*3)));
		double q[4];Policy(now,opp,prev,q);
		return u_move<q[1]?1:u_move<q[1]+q[2]?2:3;
	}
};
}}

