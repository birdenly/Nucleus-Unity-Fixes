#pragma once
#include "core.hpp"
#include <type_traits>
namespace nuf {
struct PrefsState {
    PrefsData data;
    bool dirty=false;
    template<class T> void set(const std::string& key,const T& value) {
        bool same=false;
        if constexpr(std::is_same_v<T,int>)same=data.ints.contains(key) && data.get(key,0)==value;
        else if constexpr(std::is_same_v<T,float>)same=data.floats.contains(key) && data.get(key,0.f)==value;
        else same=data.strings.contains(key) && data.get(key,std::string{})==value;
        if(same)return;
        data.set(key,value);dirty=true;
    }
    void erase(const std::string& key){if(data.has(key)){data.erase(key);dirty=true;}}
    void clear(){if(!data.ints.empty() || !data.floats.empty() || !data.strings.empty()){data=PrefsData{};dirty=true;}}
    template<class Writer> bool flush(Writer write) {
        if(!dirty)return false;
        write(data.serialize());dirty=false;return true;
    }
};
}
