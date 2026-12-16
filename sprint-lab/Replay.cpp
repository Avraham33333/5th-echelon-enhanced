// SPDX-License-Identifier: GPL-3.0-only
// Read local numeric CSVs produced by the native observer and Sprint Lab 2.8.
// Check the actual plugin math in isolation. No actor or animation simulation.
#include "NativeTime.hpp"
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <cstdio>
#include <stdexcept>

static void require(bool ok) { if(!ok) throw std::runtime_error("invalid input or replay failed"); }
static std::vector<std::string> split(const std::string& line){
    std::istringstream stream(line);
    std::vector<std::string> fields;
    for(std::string value;std::getline(stream,value,',');)fields.push_back(value);
    return fields;
}
static void replay(const wchar_t* path, bool campaign){
    std::ifstream input(path);
    std::string line;
    require(bool(std::getline(input,line)));
    const auto header=split(line);
    auto index=[&](const char* key){
        auto it=std::find(header.begin(),header.end(),key);
        require(it!=header.end());return size_t(it-header.begin());
    };
    const auto ms=index(campaign?"move_ms":"spring_ms"),ki=index("k"),speed=index("speed"),
        amount=index("amount"),sprint=index("sprint_s"),yaw=index("yaw_deg"),
        seq=index(campaign?"seq":"frame"),first=index(campaign?"start_deg":"spring_gap_deg"),
        grade=index(campaign?"stage":"route"),other=index(campaign?"target_deg":"applied"),
        role=campaign?index("role"):0u,primary=campaign?index("primary_deg"):0u,
        reason=campaign?0u:index("reason");
    unsigned evaluated=0,changed=0,skipped=0,raw=0,historySteps=0,steady=0,verified=0;
    double maxRateError=0,peakResidual=0;
    double last=-1,lastSprint=-1,seconds=0;
    native::History history;
    native::Vector velocities[36]{};
    while(std::getline(input,line)){
        const auto data=split(line);require(data.size()==header.size());
        if(campaign && data[role]!="campaign")continue;
        auto get=[&](size_t field){return std::stod(data[field]);};
        const float d=float(get(ms)*.001);
        const double k=get(ki),time=get(sprint),frame=get(seq);
        if(get(grade)!=4 || !(time>0 && get(speed)>200 && get(amount)>0 && get(amount)<=1.05 &&
            k>0 && k<=3600 && d>=.001f && d<=.05f) ||
            (!campaign && (get(other)!=0 || data[reason]!="observe"))){
            ++skipped;history.clear();continue;
        }
        const double gap=campaign?std::remainder(get(other)-get(first),360.):get(first);
        const double h=native::springSeconds(d,k);
        if(h>d){
            ++changed;
            const double actual=k*gap*h*h/d,reference=k*gap/60.;
            maxRateError=std::max(maxRateError,std::abs(actual-reference));
            require(std::abs(actual-reference)<.000001*(1+std::abs(reference)));
            if(campaign && std::abs(gap)>=1 && std::abs(gap)<179.999){
                auto diff=std::remainder(get(primary)-get(first)-k*gap*d*d,360.);
                peakResidual=std::max(peakResidual,std::abs(diff));++verified;
            }
        }else{require(d==h);++raw;}
        ++evaluated;
        // Approximate planar velocity for a continuity stress test only.
        // The original recordings contain speed and facing, no raw XY.
        if(last+1!=frame || time<lastSprint || time-lastSprint>.05) history.clear();
        last=frame;lastSprint=time;
        const double angle=get(yaw)*.017453292519943295;
        const native::Vector v{get(speed)*std::cos(angle),get(speed)*std::sin(angle)};
        seconds+=d;
        const unsigned slot=35-unsigned(frame)%36;
        velocities[slot]=v;
        require(history.push({1,2,3,4,5,6},slot,seconds,d,v));
        native::Vector mean{},result{};double covered=0;
        for(auto v2:velocities){mean.x+=v2.x/36.;mean.y+=v2.y/36.;}
        if(history.resample(mean,result,covered)){
            require(std::isfinite(native::length(result)) && covered<=native::span && covered>0);
            ++historySteps;
            if(covered==native::span) ++steady;
        }
    }
    require(input.eof() && evaluated>100 && changed>100 && historySteps>100);
    printf("%s candidate rows %u, skipped %u, timing adjusted %u, unchanged %u\n",
           campaign?"Campaign":"Private Spy (2.8 correction inactive)",evaluated,skipped,changed,raw);
    printf("  Max absolute rate error against held-gap 60 Hz formula %.7f deg/s\n",maxRateError);
    printf("  Estimated velocity history exercise %u windows, %u full-length\n",historySteps,steady);
    if(campaign){
        printf("  Native single-step validation %u measured rows, peak error %.7f deg\n",verified,peakResidual);
        require(verified>100 && peakResidual<.001);
    }
}
int wmain(int argc,wchar_t** argv){
    if(argc!=3){puts("Supply native campaign CSV and a Sprint Lab 2.8 frames.csv");return 1;}
    try {replay(argv[1],true);replay(argv[2],false);}
    catch(const std::exception& e){printf("FAIL %s\n",e.what());return 1;}
    puts("PASS offline scalar replay. Candidate rows omit runtime identity checks and are not in-game results.");
    return 0;
}
