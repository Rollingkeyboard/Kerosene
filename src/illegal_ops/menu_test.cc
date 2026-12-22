#define NOMINMAX
#include <functional>
#include <vector>
#include <string>
#include <cassert>
#include "../../include/kerosene_addon.h"
namespace util { void log(const char*,...){} void notify(const char*,...){} }
namespace ui {
struct Menu{
std::vector<std::function<void()>> actions;
Menu& action(std::string,std::string,std::function<void()> fn){actions.push_back(fn);return *this;}
Menu& link(std::string,int,std::string){return *this;}
};
Menu pages[4];int n=0;
int create(const char*,const char*){return n++;}
Menu& get(int i){return pages[i];}
}
#include "menu.hpp"
int main(){
 illegal_ops::build();
 auto &r=illegal_ops::rr4::pending;
 for(int p=1;p<=2;p++){
 auto& a=ui::pages[p].actions;
 assert(a.size()==(p==1?7:5));
 for(size_t j=0;j<a.size();j++){a[j]();assert(r.queued&&r.write==(j>0));assert(r.ids.size()==(j<2?a.size()-2:1));if(j>=2)assert(r.ids[0]==ops::points[(p==1?0:5)+j-2].owner);r={};}
 }
}
