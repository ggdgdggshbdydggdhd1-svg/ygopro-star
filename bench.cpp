#include "auto_rps_adaptive.h"
#include <vector>
#include <iostream>
#include <fstream>
#include <random>
#include <iomanip>
#include <cassert>
#include <string>
using namespace ygo::rps;
struct Score {
	double w=0,l=0,log=0,bs=0;
	int n=0;
	void add(double p[4],double q[4],int hand){
		++n;
		double sum=0,total=0;
		for(int i=1;i<=3;++i){
			assert(p[i]>0 && p[i]<=1 && q[i]>=0 && q[i]<=1);
			sum+=p[i]; total+=q[i];bs+=(p[i]-(hand==i))*(p[i]-(hand==i));
		}
		assert(std::abs(sum-1)<1e-8 && std::abs(total-1)<1e-8);
		w+=q[BeatenBy(hand)];l+=q[Beats(hand)];log-=std::log(p[hand]);
	}
	void print() const{
		std::cout<<"n "<<n<<" win "<<w<<" lost "<<l<<" tie "<<n-w-l<<" net "<<(w-l)/n<<" log "<<log/n<<" brier "<<bs/n<<"\n";
	}
};
struct Row{long long t; int id,m,r,pool;};
int main(int argc,char** argv){
	std::cout<<std::fixed<<std::setprecision(4);
	Model a; AdaptiveModel b;
	a.Configure({});b.Configure({});
	double p[4],q[4];
	b.Policy(1000,1,0,q);
	assert(std::abs(q[1]-1./3)<1e-10 && std::abs(q[2]-q[3])<1e-10);
	b.Observe(1000,1,3,0,false); b.Distribution(1000,0,0,p);
	assert(std::abs(p[3]-1./3)<1e-10);
	b.Configure({}); b.Distribution(1000,1,0,p);assert(std::abs(p[3]-1./3)<1e-10);
	if(argc>1){
		std::ifstream in(argv[1]);std::vector<Row> v;Row r;int n=0;
		while(in>>r.t>>r.id>>r.m>>r.r>>r.pool){v.push_back(r);n+=r.pool;}
		assert(n);
		int train=n*3/4;
		int i=0;
		Score old[6],fresh[6];
		for(const auto &row:v){
			r=row;
			if(r.pool) {
				int group=i<train?0:3;
				if(group==3 && argc<3) break;
				++i;
				a.Distribution(r.t,r.id,r.r,p);
				q[1]=q[2]=q[3]=0;
				q[a.Decide(r.t,r.id,r.r,.5,.5)]=1.;
				for(int k:{group,group+1+(r.r>0)}) old[k].add(p,q,r.m);
				b.Distribution(r.t,r.id,r.r,p);b.Policy(r.t,r.id,r.r,q);
				for(int k:{group,group+1+(r.r>0)}) fresh[k].add(p,q,r.m);
			}
			a.Observe(r.t,r.id,r.m,r.r,r.pool);
			b.Observe(r.t,r.id,r.m,r.r,r.pool);
		}
		for(int j=0;j<6;++j) if(old[j].n) {
			std::cout<<j<<" v3 ";old[j].print();std::cout<<j<<" v4 ";fresh[j].print();
		}
	}
	// Independent simulated opponents: play until decided, using separate tie paths.
	for(int type=0;type<7;++type){
		std::cout<<"sim "<<type;
		for(int ver=0;ver<2;++ver){
			int wins=0,n=0,ties=0;
			for(int seed=1;seed<=200;++seed){
				a.Reset();b.Configure({});
				std::mt19937 gen(1279*seed+type);
				std::uniform_real_distribution<double> u(0,1);
				int last=0;
				for(int turn=0;turn<60;++turn) {
					int prev=0;
					for(int j=0;j<30;++j) {
						long long t=10000LL+turn*600000+j*500;
						double x=u(gen), y=u(gen), z=u(gen);
						int m=ver?b.Decide(t,1,prev,x,y):a.Decide(t,1,prev,x,y);
						int h=1+int(3*z);
						if(type==0) h=2;
						if(type==1) h=1+(turn+seed)%3;
						if(type==2) h=1+(turn+seed)%2;
						if(type==3) h=1+(turn/10+seed)%3;
						if(type==4) h=prev?BeatenBy(prev):h;
						if(type==5) h=z<.65?2:z<.825?1:3;
						if(type==6) h=1+int(3*z);
						if(ver)b.Observe(t,1,h,prev);else a.Observe(t,1,h,prev);
						last=h;
						if(m==h){prev=m;++ties;continue;}
						++n;wins+=Beats(m)==h;break;
					}
				}
				(void)last;
			}
			std::cout<<" v"<<ver+3<<" "<<wins<<"/"<<n<<"="<<double(wins)/n<<" ties="<<ties;
		}
		std::cout<<"\n";
	}
}
