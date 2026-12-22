#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cassert>
#include <sstream>
#include <iostream>
#include "../../include/kerosene_addon.h"
#include "live.hpp"
#include "timers.hpp"
using timers::Word;
using timers::Addr;
using Row=timers::Site;
static unsigned char* image;
static constexpr size_t length=0x6980000;
static std::string message;
static int writes=0,failAt=0;
static bool roam=true,change=false;
static Row* rows;
static timers::Gang gangs[15];
static timers::Table header;
static const Word ids[]={0x3953cce8,0x56e1500e,0x4a01380e,0xab25ee93,0xd07a0139,0x2e7a0f25,0x96c8a5c5,0x0043448f};
void say(const std::string& s){message=s;}
static std::string report;
static int flows=0,reads=0;
static const void* unreadable=nullptr;
static bool unstable=false;
void logline(const std::string& line){report+=line+"\n";}
static uint64_t native,key,result;
static int argc;
live::Hook getHook(){
 return {[](){return live::build;},[](){return true;},[](Word*,Word*,int){return 1;},
  [](uint64_t){return 1;},[](uint64_t n){native=n;argc=0;},[](uint64_t p){
   if(!argc++)key=p;
   else *reinterpret_cast<uint64_t*>(p)=native==live::integer?2:1;
  },[](){assert(key);result=1;return &result;}};
}
template<typename T>T resolveHook(HMODULE,const char*);
#define GetModuleHandleW(x) ((HMODULE)1)
#include "runtime.hpp"
#undef GetModuleHandleW
static void* mockImage(size_t* n){*n=length;return image;}
static int mockRead(const void* a,void* b,size_t n){++reads;
 if(a==unreadable)return 0;
 std::memcpy(b,a,n);
 if(unstable&&a==rows)image[262136+12]^=1;
 return 1;}
static int mockWrite(void* a,const void* b,size_t n){
 assert(n==12);
 assert((Addr(a)-Addr(rows))%88==44);
 if(++writes==failAt)return 0;
 std::memcpy(a,b,n);
 if(change)rows[0].status^=1;
 return 1;
}
static int saveState=0;
static int mockSave(){return saveState;}
static int mockFlow(rr4::Flow* f){++flows;*f={1,roam,0,0};return 1;}
template<typename T>T resolveHook(HMODULE,const char* name){
 FARPROC fn=nullptr;
 if(!strcmp(name,"autosaveRunning"))fn=(FARPROC)mockSave;
 if(!strcmp(name,"getGameImage"))fn=(FARPROC)mockImage;
 if(!strcmp(name,"memRead"))fn=(FARPROC)mockRead;
 if(!strcmp(name,"memWrite"))fn=(FARPROC)mockWrite;
 if(!strcmp(name,"getFlowState"))fn=(FARPROC)mockFlow;
 T ptr{};memcpy(&ptr,&fn,sizeof ptr);return ptr;
}
void field(size_t i,Word v){std::memcpy(image+i,&v,4);}
void setup(){
 unreadable=nullptr;unstable=false;report.clear();flows=reads=0;writes=failAt=0;message.clear();roam=true;change=false;
 rr4::enabled=true;rr4::saving=rr4::blocked=false;
 for(int i=0;i<8;++i){
  rows[i]={};rows[i].id=ids[i];rows[i].status=0x890;
  rows[i].times={123,456,789};rows[i].tip=212;rows[i].unlocked=1;rows[i].history[32]=42;
 }
 for(int i=0;i<15;++i)gangs[i].id=i+1;
 header={{Addr(rows),8,8,0},{Addr(gangs),15,15,0}};
 memcpy(image+262136,&header,32);
 memset(image+400000,0,32);
}
void run(int first,int end,bool write=true){
 int before=reads;
 rr4::start({ids+first,ids+end},write,"test");
 assert(reads==before);
 for(int i=0;i<2000&&(rr4::pending.queued||rr4::pending.cursor);++i)rr4::tick(nullptr,0);
 assert(!rr4::pending.queued&&!rr4::pending.cursor);
}
std::string selectedLine(){
 auto start=report.find(" target=");
 assert(start!=std::string::npos);
 return report.substr(start,report.find('\n',start)-start);
}
int main(){
 image=(unsigned char*)VirtualAlloc(nullptr,length,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
 assert(image);rows=(Row*)VirtualAlloc(nullptr,4096,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);assert(rows);
 setup();run(0,1,false);assert(!writes&&message.find("Unrecognized")!=std::string::npos);
 field(0x6939f71,0xb411fa7e);field(0x6939f71+12,88);
 field(0x693a00d,0x3ee0477d);field(0x693a00d+12,20);
 size_t c=0x697da7f;
 field(c-8*44,0xe30a73b2);field(c-7*44,0x943db143);
 field(c,0x975bce26);field(c-8,44);field(c+44,0x61616409);field(c+36,48);
 field(c+88,0x7145cc56);field(c+80,52);field(c+132,0x03ba57ab);
 setup();run(3,4,false);
 assert(!writes&&!flows&&report.find("reason=ok")!=std::string::npos);
 assert(report.find("cooldown=123 recovery=456 restock=789")!=std::string::npos);
 std::cout<<report;
 auto rejected=[](const std::string& why){
  run(3,4,false);
  assert(!writes&&!flows&&report.find("reason="+why)!=std::string::npos);
  assert(report.find("Valid tables=0 candidates=1")!=std::string::npos);
 };
 setup();gangs[1].id=0;rejected("gang_id_zero index=1");
 // Reproduce the 0.4.1 rejection using the observed counts and a late target.
 setup();gangs[1].id=0;
 header.sites.count=14;header.sites.capacity=16;header.gangs.capacity=17;
 memcpy(image+262136,&header,32);
 for(int i=8;i<14;i++){rows[i]=rows[0];rows[i].id=timers::known[i];}
 std::swap(rows[13],rows[3]);
 rows[10].id=0xdeadbeef;
 rows[1].times={};rows[4].times={999,888,777};
 rejected("gang_id_zero index=1");
 assert(report.find("Brooks Boatworks compare=0x56e1500e matches=1")!=std::string::npos);
 assert(report.find("raw_cooldown=0 raw_recovery=0 raw_restock=0")!=std::string::npos);
 assert(report.find("La Cascara Motel compare=0xd07a0139 matches=1")!=std::string::npos);
 assert(report.find("Manatee Motel compare=0x43448f matches=1")!=std::string::npos);
 assert(report.find("raw_cooldown=999 raw_recovery=888 raw_restock=777")!=std::string::npos);
 assert(report.find("[14]=0xf/ok")!=std::string::npos);
 assert(report.find("[10]=0xdeadbeef/site_id_unknown")!=std::string::npos);
 assert(report.find("target=0xab25ee93 matches=1 table=rejected index=13 row=ok")!=std::string::npos);
 assert(report.find("raw_cooldown=123 raw_recovery=456 raw_restock=789")!=std::string::npos);
 std::cout<<report;
 setup();unreadable=gangs;rejected("gang_array_read");
 assert(report.find("matches=1 table=rejected")!=std::string::npos);
 setup();unreadable=rows;rejected("site_array_read");
 assert(report.find("target unavailable")!=std::string::npos);
 setup();unstable=true;rejected("header_changed");
 assert(report.find("target=")==std::string::npos);
 setup();rows[5].id=ids[3];rejected("site_id_duplicate");
 assert(report.find("matches=2")!=std::string::npos&&selectedLine().find("raw_cooldown")==std::string::npos);
 setup();gangs[2].id=1;rejected("gang_id_duplicate index=2");
 setup();rows[3].id=0xdeadbeef;rejected("site_id_unknown index=3 id=0xdeadbeef");
 setup();rows[3].id=rows[1].id;rejected("site_id_duplicate index=3");
 assert(report.find("matches=0")!=std::string::npos);
 setup();rows[3].unlocked=2;rejected("tasks_unlocked index=3 id=0xab25ee93 observed=2 max=1");
 assert(selectedLine().find("raw_cooldown")==std::string::npos);
 setup();rows[3].tasks.count=5;rejected("task_count index=3 id=0xab25ee93 observed=5 max=0");
 std::cout<<report;
 setup();rows[3].tasks.capacity=257;rejected("task_capacity");
 setup();rows[3].tasks.capacity=rows[3].tasks.count=1;rejected("task_pointer");
 setup();rr4::start({ids[3]},false,"test");rr4::guard(KEROSENE_EVENT_SAVE_STARTED);
 assert(!rr4::pending.queued&&!rr4::pending.cursor&&!reads&&!flows);

 for(int i=0;i<10;++i){
  int first=i<8?i:i==8?0:5,end=i<8?i+1:i==8?5:8;
  setup();Row expected[8];memcpy(expected,rows,sizeof expected);
  for(int j=first;j<end;++j)expected[j].times={};
  run(first,end);assert(writes==end-first&&message.find("verified")!=std::string::npos);
  assert(!memcmp(expected,rows,sizeof expected));
  assert(rr4::later.due);rr4::later.due=1;rr4::tick(nullptr,0);
  assert(message.find("still zero")!=std::string::npos);
  writes=0;run(first,end);assert(!writes);
 }
 setup();run(3,4);rows[3].times.cooldown=89;rr4::later.due=1;rr4::tick(nullptr,0);
 assert(message.find("0/1 sites")!=std::string::npos&&writes==1);
 setup();run(3,4,false);assert(!writes);
 setup();saveState=1;run(0,5);assert(!writes);saveState=0;
 setup();roam=false;run(0,5);assert(!writes);
 setup();rr4::start({ids[0]},true,"test");rr4::guard(KEROSENE_EVENT_SAVE_STARTED);assert(!rr4::pending.cursor&&!writes);
 setup();memcpy(image+400000,&header,32);run(0,5);assert(!writes);
 setup();rows[2].id=ids[0];run(0,5);assert(!writes);
 setup();rows[3].status=0;run(0,5);assert(!writes);
 setup();failAt=3;run(0,5);assert(writes==5&&message.find("Rollback verified")!=std::string::npos);
 for(int j=0;j<8;++j)assert(rows[j].times.cooldown==123);
 setup();change=true;run(0,1);assert(rr4::blocked);

 VirtualFree(image,0,MEM_RELEASE);VirtualFree(rows,0,MEM_RELEASE);
 std::cout<<"PASS runtime"<<std::endl;
}
