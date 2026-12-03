#include "core.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <locale>
#include <sstream>
#include <stdexcept>
namespace nuf {
static std::string lower(std::string s) {
    for (auto& c:s) if(c>='A' && c<='Z') c=char(c-'A'+'a');
    return s;
}
bool validPlayer(const std::string& v) {
    if(v.empty() || v.size()>100 || v=="." || v==".." || v.back()=='.' || v.back()==' ') return false;
    for(unsigned char c:v) if(c<32 || std::string("<>:\"/\\|?*").find(char(c))!=std::string::npos) return false;
    auto base=lower(v.substr(0,v.find('.')));
    if(base=="con" || base=="prn" || base=="aux" || base=="nul") return false;
    if(base.size()==4 && (base.substr(0,3)=="com" || base.substr(0,3)=="lpt") && base[3]>='0' && base[3]<='9') return false;
    if(base.size()==5 && (base.substr(0,3)=="com" || base.substr(0,3)=="lpt") &&
       static_cast<unsigned char>(base[3])==0xc2 && (static_cast<unsigned char>(base[4])==0xb9 ||
       static_cast<unsigned char>(base[4])==0xb2 || static_cast<unsigned char>(base[4])==0xb3)) return false;
    return true;
}
template<class T> static T number(const std::string& s, T lo, T hi) {
    std::istringstream in(s); in.imbue(std::locale::classic()); T v{};
    if(!(in>>v) || !in.eof() || !std::isfinite(double(v)) || v<lo || v>hi)
        throw std::runtime_error("Invalid numeric value: "+s);
    return v;
}
Config parseArgs(const std::vector<std::string>& a) {
    Config c;
    for(size_t i=1;i<a.size();++i) {
        auto k=lower(a[i]);
        if(k!="-screen-width" && k!="-screen-height" && k!="-aspect" && k!="-playersave" &&
           k!="-uiautoscale" && k!="-ui" && k!="-fpslimit" && k!="-injectdlls" && k!="-fov" && k!="-nuf-forceperspective" && k!="-nuf-screenlock") continue;
        if(++i==a.size()) throw std::runtime_error("Missing value for "+k);
        const auto& v=a[i];
        if(k=="-screen-width") c.width=number<int>(v,64,32768);
        else if(k=="-screen-height") c.height=number<int>(v,64,32768);
        else if(k=="-aspect") { c.aspect=number<float>(v,0,32); if(c.aspect>0 && c.aspect<0.05f) throw std::runtime_error("Aspect too small"); }
        else if(k=="-playersave") { if(!validPlayer(v)) throw std::runtime_error("Invalid player folder name"); c.player=v; }
        else if(k=="-uiautoscale") c.uiAuto=number<int>(v,0,1)!=0;
        else if(k=="-nuf-forceperspective") c.forcePerspective=number<int>(v,0,1)!=0;
        else if(k=="-nuf-screenlock") c.screenLock=number<int>(v,0,1)!=0;
        else if(k=="-ui") c.uiScale=number<float>(v,0.05f,20.f);
        else if(k=="-fpslimit") c.fps=number<int>(v,0,1000);
        else if(k=="-fov") c.fov=number<float>(v,0,179);
        else {
            std::istringstream list(v); std::string part;
            while(std::getline(list,part,',')) {
                auto first=part.find_first_not_of(" \t");
                if(first!=std::string::npos) c.dlls.push_back(part.substr(first,part.find_last_not_of(" \t")-first+1));
            }
        }
    }
    return c;
}
PrefsData PrefsData::parse(const std::string& bytes) {
    auto j=nlohmann::json::parse(bytes);
    if(!j.is_object()) throw std::runtime_error("prefs.json must be an object");
    PrefsData d;
    for(const auto* group:{"Ints","Floats","Strings"}) {
        if(!j.contains(group)) continue;
        if(!j[group].is_object()) throw std::runtime_error(std::string("Invalid preference group: ")+group);
        for(auto it=j[group].begin();it!=j[group].end();++it) {
            const auto& v=it.value();
            if(std::string(group)=="Ints") {
                if(!v.is_number_integer() || v.get<double>()<std::numeric_limits<int>::min() || v.get<double>()>std::numeric_limits<int>::max()) throw std::runtime_error("Invalid int preference");
                d.ints[it.key()]=v.get<int>();
            } else if(std::string(group)=="Floats") {
                if(!v.is_number() || !std::isfinite(v.get<float>())) throw std::runtime_error("Invalid float preference");
                d.floats[it.key()]=v.get<float>();
            } else {
                if(!v.is_string()) throw std::runtime_error("Invalid string preference");
                d.strings[it.key()]=v;
            }
        }
    }
    return d;
}
std::string PrefsData::serialize() const { return nlohmann::json{{"Ints",ints},{"Floats",floats},{"Strings",strings}}.dump(2); }
void PrefsData::erase(const std::string& k) { ints.erase(k); floats.erase(k); strings.erase(k); }
bool PrefsData::has(const std::string& k) const { return ints.contains(k)||floats.contains(k)||strings.contains(k); }
void PrefsData::set(const std::string& k,int v) { erase(k); ints[k]=v; }
void PrefsData::set(const std::string& k,float v) { if(!std::isfinite(v)) throw std::runtime_error("Non-finite preference float"); erase(k); floats[k]=v; }
void PrefsData::set(const std::string& k,const std::string& v) { erase(k); strings[k]=v; }
int PrefsData::get(const std::string& k,int d) const { return ints.contains(k)?ints[k].get<int>():d; }
float PrefsData::get(const std::string& k,float d) const { return floats.contains(k)?floats[k].get<float>():d; }
std::string PrefsData::get(const std::string& k,const std::string& d) const { return strings.contains(k)?strings[k].get<std::string>():d; }
}
