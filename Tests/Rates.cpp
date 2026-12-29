// SPDX-License-Identifier: MPL-2.0
#include "BriefingRates.h"
#include <cassert>
#include <cstdio>
#include <initializer_list>
using namespace Briefing;
static void check(Pair p, double production, double consumption)
{
    assert(std::abs(p.production-production) < 0.00001);
    assert(std::abs(p.consumption-consumption) < 0.00001);
}
int main()
{
    {
        DeviceHistory a,b;
        Window reference;
        for(int t=0;t<7900;++t){
            if(t%4==0){a.record(t,1000);a.record(t,5);reference.record(t,{1005,0});}
            if(t%9==0){b.record(t,17);reference.record(t,{17,0});}
            if(t%60==0){a.expire(t);b.expire(t);}
            if(t<4 || t%17==0)for(int span:{60,300,900,3600}){
                check({a.rate(t,span)+b.rate(t,span),0},reference.rate(t,span).production,0);
            }
        }
        assert(a.expire(11501) && b.expire(11501));
        a.record(12000,6);
        assert(a.rate(12000,60)==0 && a.rate(12060,60)==6 && a.rate(12061,60)==0);
        assert(!a.expire(15600) && a.expire(15601));
        puts("PASS per-machine sums, simultaneous events, four ranges, sparse expiry, completed seconds");
    }
    // Simulate a factory that switches recipes while ten machines are retired.
    // Compare the raw per-device rates with the independent item-level series.
    {
        std::vector<DeviceHistory> machines(1000);
        Window aggregate;
        for(int t=0;t<7500;++t){
            for(int i=0;i<500;++i){
                if(i<10 && t>=1900)continue;
                const int route=(i+t/700)%2;
                auto& series=machines[route*500+i];
                const int amount=11+i%13;
                series.record(t,amount);
                series.record(t,5);
                aggregate.record(t,{double(amount+5),0});
            }
            if(t%60==0)for(auto& series:machines)series.expire(t);
            if(t==1899 || t==2000 || t==3601 || t==5700 || t==7499){
                for(int span:{60,300,900,3600}){
                    double sum=0;
                    for(const auto& series:machines)sum+=series.rate(t,span);
                    check({sum*unit(true),0},aggregate.rate(t,span).production*unit(true),0);
                }
            }
        }
        for(int i=0;i<10;++i)assert(machines[i].rate(7500,3600)==0 && machines[i+500].rate(7500,3600)==0);
        puts("PASS 500 simulated machines, recipe changes, retirement, fluid conversion and full-hour totals");
    }
#ifdef FB_GAME_FIXTURES
    #include "GameData.inl"
#endif
    assert(depletion(14602,{900,960})==14602.0/60);
    assert(depletion(0,{0,15})==0 && depletion(90,{1,1})<0);
    assert(depletion(100,{50,30})<0 && depletion(10,{0.5,1.5})==10);
    assert(percent(510,600)==85 && percent(510,960)==53.125);
    assert(percent(0,0)<0 && percent(125,100)==125);
    Window oldRecipe, newRecipe;
    oldRecipe.record(10,{25,0}); newRecipe.record(58,{15,0});
    check(oldRecipe.rate(60),25,0); check(newRecipe.rate(60),15,0);
    check(oldRecipe.rate(71),0,0); check(newRecipe.rate(71),15,0);
    check(oldRecipe.rate(75,300),20,0);
    puts("PASS depletion, efficiency, share and separate recipe histories");
    Window w;
    check(w.rate(0),0,0);
    w.record(0,event(true,3,false));
    w.record(0,event(false,2,false));
    w.record(0,event(true,999,true));
    w.record(0,event(false,999,true));
    check(w.rate(1),180,120);
    check(w.rate(30),6,4);
    w.record(59,{1,0});
    w.record(60,{4,5});
    check(w.rate(60),4,2);
    check(w.rate(61),5,5);
    w.record(61,{7,8});
    check(w.rate(62),12,13);
    check(w.rate(121),7,8);
    check(w.rate(122),0,0);
    check(w.rate(100000),0,0);
    check(recipe(3,2,cycles(6,false),1.5),45,20);
    check(recipe(3,2,cycles(6,true),2),0,0);
    check(recipe(3,2,cycles(0,false),2),0,0);
    check(recipe(3000,5000,cycles(2,false),1).scaled(unit(true)),90,150);
    assert(fuelPerMinute(75,300)==15 && fuelPerMinute(75,0)==0);
    Window stress;
    for (int s=0;s<3600;s++) {
        for (int i=0;i<1000;i++) stress.record(s,{1,2});
        check(stress.rate(s+1),60000,120000);
    }
    {
        Window history;
        assert(Window::trend(&history,0,3600,1).count==0);
        for (int s=0;s<=7800;++s) {
            history.record(s,{double(s%7),double(s%11)});
            if (s!=0 && s%113!=0 && s!=60 && s!=61 && s!=3600 && s!=7800) continue;
            for(int range : {60,300,900,3600}) {
                auto graph=Window::trend(&history,s,range,0.001);
                const int span=s<range?s:range;
                assert(graph.span==span && graph.count<=60);
                if (!span) continue;
                assert(graph.count>0 && graph.age(graph.count-1)==0);
                auto reference=[](int start,int end) {
                    Pair r;
                    for(int k=start;k<end;k++) r.add({double(k%7),double(k%11)});
                    return r.scaled(60.0/(end-start));
                };
                Pair expected=reference(s-span,s);
                check(history.rate(s,range),expected.production,expected.consumption);
                for(int i=0;i<graph.count;i++) {
                    const int end=s-graph.age(i);
                    const int a=end-graph.smoothing;
                    const auto p=reference(a<s-span?s-span:a,end).scaled(0.001);
                    check(graph.values[i],p.production,p.consumption);
                }
            }
        }
        check(history.rate(11401,3600),0,0);
        check(Window::trend(nullptr,300,300,1).values[59],0,0);
        puts("PASS 4 history ranges, exact averages and plotted samples, warmup, idle, fluids, double rollover");
    }
    puts("PASS 60s window, warmup, transfers, rollover, idle expiry, boost, pause, fluid, fuel, 3.6M events");
}
