// SPDX-License-Identifier: MPL-2.0
#pragma once
#include <cmath>
#include <cstdint>
#include <vector>

// No dependency on Unreal. All amounts are in game inventory units until presentation.
namespace Briefing
{
struct Pair
{
    double production = 0;
    double consumption = 0;
    void add(const Pair& other)
    {
        production += other.production;
        consumption += other.consumption;
    }
    Pair scaled(double k) const { return { production*k, consumption*k }; }
    bool empty() const { return production == 0 && consumption == 0; }
};

inline double unit(bool fluid) { return fluid ? 0.001 : 1.0; }
inline double cycles(double seconds, bool paused)
{
    return !paused && std::isfinite(seconds) && seconds > 0 ? 60.0/seconds : 0.0;
}
inline Pair recipe(double output, double input, double perMinute, double boost)
{
    return {output*perMinute*boost, input*perMinute};
}
inline double fuelPerMinute(double megawatts, double energyPerUnit)
{
    return energyPerUnit > 0 && megawatts > 0 ? megawatts*60.0/energyPerUnit : 0;
}
inline Pair event(bool output, int quantity, bool hasCounterpart)
{
    if (hasCounterpart || quantity <= 0) return {};
    return output ? Pair{double(quantity),0} : Pair{0,double(quantity)};
}

// Result in minutes. A negative value means no measurable deficit.
inline double depletion(double stock, Pair actual)
{
    const double loss=actual.consumption-actual.production;
    return loss>1.e-6 ? (stock>0 ? stock/loss : 0) : -1;
}
inline double percent(double actual,double base)
{
    return base>1.e-6 ? 100.0*actual/base : -1;
}
constexpr int MaxHistory = 3600;
constexpr int PointLimit = 60;
struct Trend
{
    Pair values[PointLimit]{};
    int count = 0;
    int span = 0;
    int step = 1;
    int smoothing = 10;
    int age(int i) const { return (count-1-i)*step; }
};

// A stamped ring permits sparse items to remain idle without a per-tick write.
// The extra slot holds the in-progress second, excluded from all reports.
class Window
{
    static constexpr int Slots = MaxHistory+1;
    struct Bucket { std::int64_t stamp = -1; Pair total; };
    Bucket buckets[Slots]{};
    Pair sum(std::int64_t end, int length) const
    {
        Pair result;
        for (auto t=end-length;t<end;++t)
        {
            const Bucket& b=buckets[t%Slots];
            if (b.stamp==t) result.add(b.total);
        }
        return result;
    }
public:
    void record(std::int64_t second, Pair change)
    {
        if (second < 0 || change.empty()) return;
        Bucket& bucket = buckets[second % Slots];
        if (bucket.stamp != second) bucket = {second, {}};
        bucket.total.add(change);
    }
    static int coverage(std::int64_t completed,int requested)
    {
        if (completed<=0 || requested<=0) return 0;
        if (requested>MaxHistory) requested=MaxHistory;
        return completed<requested ? int(completed) : requested;
    }
    Pair rate(std::int64_t completed, int requested=60) const
    {
        const int span=coverage(completed,requested);
        return span ? sum(completed,span).scaled(60.0/span) : Pair{};
    }
    // Newest point always ends at the latest complete second. Densely sample
    // the available interval during warmup. Never use data before the selection.
    static Trend trend(const Window* source,std::int64_t completed,int requested,double scale)
    {
        Trend graph;
        graph.span=coverage(completed,requested);
        if (!graph.span) return graph;
        graph.step=(graph.span+PointLimit-1)/PointLimit;
        graph.count=(graph.span+graph.step-1)/graph.step;
        graph.smoothing=graph.step<10 ? 10 : graph.step;
        if (source)
        {
            for(int i=0;i<graph.count;++i)
            {
                const int age=graph.age(i);
                const int available=graph.span-age;
                const int n=available<graph.smoothing ? available : graph.smoothing;
                graph.values[i]=source->sum(completed-age,n).scaled(60.0*scale/n);
            }
        }
        return graph;
    }
};
// One sparse series per device, item, direction and recipe. Inventory
// quantities are integral; apply fluid scaling only at presentation.
class DeviceHistory
{
    struct Sample { std::uint32_t second, amount; };
    std::vector<Sample> samples;
public:
    void record(std::int64_t t, std::uint32_t units)
    {
        if (t<0 || !units) return;
        const auto stamp=std::uint32_t(t);
        if (!samples.empty() && samples.back().second==stamp &&
            UINT32_MAX-samples.back().amount>=units)
            samples.back().amount+=units;
        else samples.push_back({stamp,units});
    }
    bool expire(std::int64_t now)
    {
        std::size_t n=0;
        while(n<samples.size() && std::uint32_t(now)-samples[n].second>MaxHistory) ++n;
        if(n) samples.erase(samples.begin(),samples.begin()+n);
        return samples.empty();
    }
    double rate(std::int64_t now,int requested) const
    {
        const auto span=std::uint32_t(Window::coverage(now,requested));
        if(!span) return 0;
        double total=0;
        for(auto it=samples.rbegin();it!=samples.rend();++it)
        {
            const auto age=std::uint32_t(now)-it->second;
            if(age>span) break;
            if(age) total+=it->amount;
        }
        return total*60.0/span;
    }
};
}
