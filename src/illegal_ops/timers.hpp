#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <set>
#include <string>
#include <sstream>
#include <vector>

namespace timers {
using Addr=uintptr_t;
using Word=uint32_t;
struct Array {Addr data; uint16_t count,capacity; Word reserved;};
struct Table {Array sites,gangs;};
struct Times {Word cooldown,recovery,restock;};
struct Site {
 Word id,status;
 unsigned char history[36];
 Times times;
 Word tip;
 unsigned char flags[5],unlocked,padding[6];
 Array tasks;
};
struct Gang {Word id; unsigned char rest[16];};
static_assert(sizeof(Table)==32 && sizeof(Site)==88 && sizeof(Gang)==20);
static_assert(offsetof(Site,times)==44 && sizeof(Times)==12 && offsetof(Site,tasks)==72);
constexpr Word known[]={0x4162581a,0x56cfd6e2,0xe6902700,0x7fc09fac,0xd8e66f3b,0xc41c3def,0xfb08eb6e,0xca5c31e9,0xaac2bafb,0x4b3cabc3,0x5fe3c3ea,0xc6168629,0x865ff13b,0x28173bc2,0x4058221e,0xe1be0096,0x06f093e8,0x43cbea22,0x9571600d,0x7bdf2ca6,0x2163727e,0xae6567c4,0xf7cab3c1,0x2e7a0f25,0x0cd52291,0x0043448f,0x96c8a5c5,0x56e1500e,0x3953cce8,0xab25ee93,0xd07a0139,0x4a01380e,0xdfbba237,0x70e97b95,0x8e304ce4,0x2c2805fa,0x4f0275f5,0xcbc14f15,0x889f3695,0x8d415898,0x0199cf00,0x67370147,0x0c5eab74,0xae66d898,0x932cc5e2};
template<class T> bool same(const T& a,const T& b){return std::memcmp(&a,&b,sizeof(T))==0;}
bool pointer(Addr a){return a>=65536 && a<0x00007fffffff0000ULL && !(a&7);}
const char* headerError(const Table& t){
 if(t.gangs.count!=15)return "gang_count";
 if(t.gangs.capacity<15||t.gangs.capacity>128)return "gang_capacity";
 if(t.sites.count<2||t.sites.count>std::size(known))return "site_count";
 if(t.sites.capacity<t.sites.count||t.sites.capacity>256)return "site_capacity";
 if(!pointer(t.sites.data))return "site_pointer";
 if(!pointer(t.gangs.data))return "gang_pointer";
 if(t.sites.data+sizeof(Site)*t.sites.capacity>t.gangs.data &&
    t.gangs.data+sizeof(Gang)*t.gangs.capacity>t.sites.data)return "array_overlap";
 return nullptr;
}
bool plausible(const Table& t){return !headerError(t);}
struct View {
 Addr root{};
 Table table{};
 std::vector<Site> rows;
};
struct Diagnostic {
 const char* reason="ok";
 int index=-1;
 Word id=0;
 int observed=-1,limit=-1;
 bool fail(const char* why,int i=-1,Word owner=0,int value=-1,int expected=-1){
  reason=why;index=i;id=owner;observed=value;limit=expected;return false;
 }
 std::string describe() const {
  std::ostringstream s;
  s<<"reason="<<reason;
  if(index>=0)s<<" index="<<index<<" id=0x"<<std::hex<<id<<std::dec;
  if(observed>=0)s<<" observed="<<observed;
  if(limit>=0)s<<" max="<<limit;
  return s.str();
 }
};
struct Audit {
 bool gangsRead=false,sitesRead=false,stable=false;
 std::array<Gang,15> gangs{};
 std::array<Diagnostic,15> gangChecks{};
 std::vector<Site> rows;
 std::vector<Diagnostic> siteChecks;
};
template<class IO> bool capture(IO& io,Addr root,View& out,Diagnostic& diag,Audit* report=nullptr){
 diag={};
 Audit local;
 Audit& a=report?*report:local;
 if(report)a={};
 View v;v.root=root;
 if(!io.get(root,v.table))return diag.fail("header_read");
 if(auto why=headerError(v.table))return diag.fail(why);
 auto& t=v.table;
 // Collect both arrays before interpreting either. Never follow a nested task pointer.
 a.gangsRead=io.get(t.gangs.data,a.gangs);
 a.rows.resize(t.sites.count);
 a.sitesRead=io.read(t.sites.data,a.rows.data(),a.rows.size()*sizeof(Site));
 Table now{};
 if(!io.get(root,now))return diag.fail("header_reread");
 if(!same(now,t))return diag.fail("header_changed");
 a.stable=true;
 bool valid=true;
 auto reject=[&](const Diagnostic& failure){
  if(valid)diag=failure;
  valid=false;
 };
 std::set<Word> groupIds,locations;
 if(!a.gangsRead){Diagnostic d;d.fail("gang_array_read");reject(d);}
 else for(int i=0;i<15;i++){
  auto id=a.gangs[i].id;
  auto& d=a.gangChecks[i];
  if(!id)d.fail("gang_id_zero",i);
  else if(!groupIds.insert(id).second)d.fail("gang_id_duplicate",i,id);
  if(d.index>=0)reject(d);
 }
 if(!a.sitesRead){Diagnostic d;d.fail("site_array_read");reject(d);}
 else {
  a.siteChecks.resize(t.sites.count);
  for(int i=0;i<t.sites.count;i++){
   const auto& row=a.rows[i];
   auto& d=a.siteChecks[i];
   if(std::find(std::begin(known),std::end(known),row.id)==std::end(known))
    d.fail("site_id_unknown",i,row.id);
   else if(!locations.insert(row.id).second)d.fail("site_id_duplicate",i,row.id);
   else if(row.unlocked>1)d.fail("tasks_unlocked",i,row.id,row.unlocked,1);
   else if(row.tasks.count>row.tasks.capacity)d.fail("task_count",i,row.id,row.tasks.count,row.tasks.capacity);
   else if(row.tasks.capacity>256)d.fail("task_capacity",i,row.id,row.tasks.capacity,256);
   else if(row.tasks.count&&!pointer(row.tasks.data))d.fail("task_pointer",i,row.id);
   if(d.index>=0)reject(d);
  }
 }
 if(!valid)return false;
 if(report)v.rows=a.rows;else v.rows=std::move(a.rows);
 out=std::move(v);return true;
}
template<class IO> bool capture(IO& io,Addr root,View& out){
 Diagnostic d;return capture(io,root,out,d);
}
struct Change {Addr addr;Site before;};
struct Plan {std::vector<Change> edits;unsigned absent=0;};
template<class Stats> bool prepare(const View& v,const std::vector<Word>& ids,Stats check,Plan& plan){
 plan={};
 if(ids.empty())return false;
 std::set<Word> unique;
 Plan work;
 for(auto id:ids){
  if(!unique.insert(id).second)return false;
  auto it=std::find_if(v.rows.begin(),v.rows.end(),[&](auto& r){return r.id==id;});
  if(it==v.rows.end()){
   if(!check(id,nullptr))return false;
   ++work.absent;continue;
  }
  if(!check(id,&*it))return false;
  if(same(it->times,Times{}))continue;
  if(!(it->status&0x10)||!(it->status&0x80)||
     it->times.cooldown>INT32_MAX||it->times.recovery>INT32_MAX||it->times.restock>INT32_MAX)return false;
  work.edits.push_back({v.table.sites.data+sizeof(Site)*size_t(it-v.rows.begin()),*it});
 }
 plan=std::move(work);return true;
}
enum class Result { verified, cancelled, rolledBack, uncertain };
template<class IO> Result apply(IO& io,const View& view,const Plan& plan){
 auto stable=[&](){Table current{};return io.get(view.root,current)&&same(view.table,current);};
 auto matches=[&](const Change& e,bool reset){
  Site row{},expected=e.before;
  if(reset)expected.times={};
  return io.get(e.addr,row)&&same(row,expected);
 };
 if(plan.edits.empty()||!stable())return Result::cancelled;
 constexpr size_t offset=offsetof(Site,times);
 for(auto& e:plan.edits)if(!matches(e,false)||!io.writable(e.addr+offset,sizeof(Times)))return Result::cancelled;
 size_t attempted=0;
 bool ok=true;
 for(auto& e:plan.edits){
  if(!stable()||!matches(e,false)){ok=false;break;}
  ++attempted;
  if(!io.put(e.addr+offset,Times{})||!matches(e,true)){ok=false;break;}
 }
 if(ok&&stable()&&std::all_of(plan.edits.begin(),plan.edits.end(),[&](auto& e){return matches(e,true);}))return Result::verified;
 bool restored=true;
 while(attempted){
  auto& e=plan.edits[--attempted];
  if(!stable()){restored=false;break;}
  if(matches(e,false))continue;
  if(!matches(e,true)||!io.put(e.addr+offset,e.before.times)||!matches(e,false))restored=false;
 }
 return restored?Result::rolledBack:Result::uncertain;
}
}
