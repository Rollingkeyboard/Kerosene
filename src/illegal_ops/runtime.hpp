#pragma once
#include "timers.hpp"
#include "sites.hpp"
#include <deque>
#include <chrono>

namespace rr4 {
using namespace timers;
struct Flow {int running,ticking,busy,nodes;};
struct Game {
 void* (*image)(size_t*){};
 int (*load)(const void*,void*,size_t){};
 int (*store)(void*,const void*,size_t){};
 int (*autosave)(){};
 int (*flow)(Flow*){};
 Addr base{},end{};
 bool read(Addr a,void* dst,size_t n)const{return load(reinterpret_cast<const void*>(a),dst,n)!=0;}
 template<class T> bool get(Addr a,T& out)const{return read(a,&out,sizeof out);}
 bool writable(Addr a,size_t n)const{
  MEMORY_BASIC_INFORMATION info{};
  return VirtualQuery(reinterpret_cast<void*>(a),&info,sizeof info)&&info.State==MEM_COMMIT&&
   info.Protect==PAGE_READWRITE && info.Type==MEM_PRIVATE &&
   a+n<=Addr(info.BaseAddress)+info.RegionSize;
 }
 bool put(Addr a,const Times& value)const{
  return writable(a,sizeof value)&&store(reinterpret_cast<void*>(a),&value,sizeof value);
 }
 bool freeRoam()const{
  Flow state{};
  return autosave&&autosave()==0&&flow&&flow(&state)&&state.running&&state.ticking&&!state.busy;
 }
 bool connect(){
  auto m=GetModuleHandleW(L"ViceHook.dll");
  if(!m)return false;
  image=resolveHook<decltype(image)>(m,"getGameImage");
  load=resolveHook<decltype(load)>(m,"memRead");
  store=resolveHook<decltype(store)>(m,"memWrite");
  flow=resolveHook<decltype(flow)>(m,"getFlowState");
  autosave=resolveHook<decltype(autosave)>(m,"autosaveRunning");
  if(!store||!flow||!autosave)return false;
  if(!image||!load)return false;
  size_t size=0;
  base=Addr(image(&size));end=base+size;
  if(!base||size<0x697dcd8||size>0x20000000)return false;
  // Xbox 1.0.2.1 serializer descriptors, checked anew for every request.
  auto eq=[&](size_t rva,Word expected){Word w=0;return get(base+rva,w)&&w==expected;};
  constexpr size_t c=0x697da7f;
  return eq(0x6939f71,0xb411fa7e)&&eq(0x6939f71+12,sizeof(timers::Site))&&
         eq(0x693a00d,0x3ee0477d)&&eq(0x693a00d+12,sizeof(Gang))&&
         eq(c-8*44,0xe30a73b2)&&eq(c-7*44,0x943db143)&&
         eq(c,0x975bce26)&&eq(c-8,44)&&eq(c+44,0x61616409)&&eq(c+36,48)&&
         eq(c+88,0x7145cc56)&&eq(c+80,52)&&eq(c+132,0x03ba57ab);
 }
};
struct Request {
 Game io;
 Addr cursor{};
 bool queued=false;
 std::string label;
 unsigned frames=0;
 double peakMs=0;
 const char* firstFailure=nullptr;
 std::vector<Word> ids;
 std::vector<Addr> roots;
 bool write=false;
 unsigned candidates=0;
 std::deque<std::string> lines;
 ULONGLONG deadline=0;
};
// Only log row IDs, validation labels and candidate fields for the supported sites.
void describeAudit(Request& r,const Audit& a,bool valid){
 if(!a.stable)return;
 auto prefix="RR4.2 #"+std::to_string(r.candidates)+" ";
 auto rows=[&](const char* label,const auto& records,const auto& checks){
  for(size_t i=0;i<records.size();i+=4){
   std::ostringstream line;
   line<<prefix<<label;
   for(size_t j=i;j<std::min(i+4,records.size());++j){
    line<<" ["<<j<<"]=0x"<<std::hex<<records[j].id<<std::dec<<"/"<<checks[j].reason;
    if(checks[j].observed>=0)line<<"("<<checks[j].observed<<"/"<<checks[j].limit<<")";
   }
   r.lines.push_back(line.str());
  }
 };
 if(a.gangsRead)rows("gang",a.gangs,a.gangChecks);
 else r.lines.push_back(prefix+"gang_array_read failed");
 if(!a.sitesRead){r.lines.push_back(prefix+"site_array_read failed; target unavailable");return;}
 rows("site",a.rows,a.siteChecks);
 for(const auto& point:ops::points){
  Word id=point.owner;
  bool selected=std::find(r.ids.begin(),r.ids.end(),id)!=r.ids.end();
  size_t matches=0,index=0;
  for(size_t i=0;i<a.rows.size();++i)if(a.rows[i].id==id){++matches;index=i;}
  std::ostringstream line;
  line<<prefix<<point.name<<(selected?" target=0x":" compare=0x")<<std::hex<<id<<std::dec<<" matches="<<matches
      <<" table="<<(valid?"structural_pass":"rejected");
  if(matches==1){
   auto& row=a.rows[index];
   line<<" index="<<index<<" row="<<a.siteChecks[index].reason<<" status=0x"<<std::hex<<row.status<<std::dec;
   if(a.siteChecks[index].index<0)
    line<<" raw_cooldown="<<row.times.cooldown<<" raw_recovery="<<row.times.recovery<<" raw_restock="<<row.times.restock;
  }
  r.lines.push_back(line.str());
 }
}
Request pending;
bool enabled=true,saving=false,blocked=false;
struct Recheck {
 ULONGLONG due{};
 Game io;
 Addr root{};
 std::vector<Word> changed;
};
Recheck later;
void verifyLater(){
 auto check=std::move(later);later={};
 View view;
 if(saving||!check.io.freeRoam()||!capture(check.io,check.root,view)){
  logline("RR4 follow-up unavailable after state change");return;
 }
 size_t zeros=0;
 for(auto id:check.changed){
  auto it=std::find_if(view.rows.begin(),view.rows.end(),[&](auto& row){return row.id==id;});
  if(it!=view.rows.end()&&same(it->times,Times{}))++zeros;
 }
 auto msg="After 2s: "+std::to_string(zeros)+"/"+std::to_string(check.changed.size())+" sites still zero. Respawn unconfirmed.";
 logline("RR4 "+msg);say(msg);
}

void done(const std::string& msg){
 pending={}; logline("RR4 "+msg); say(msg);
}
void guard(unsigned event){
 if(event==KEROSENE_EVENT_SAVE_DONE){saving=false;return;}
 if(event==KEROSENE_EVENT_SAVE_STARTED)saving=true;
 if(event==KEROSENE_EVENT_SAVE_STARTED||event==KEROSENE_EVENT_PLAYER_SPAWNED||
    event==KEROSENE_EVENT_MISSION_STARTED||event==KEROSENE_EVENT_EFFECTS_OFF){
  if(later.due){later={};logline("RR4 follow-up cancelled by state change");}
  if(pending.cursor||pending.queued)done("State changed. Timer check cancelled.");
 }
}
void start(std::vector<Word> ids,bool write,const char* label){
 if(later.due){say("Waiting for timer recheck.");return;}
 if(pending.cursor||pending.queued){say("Timer check already running.");return;}
 if(!enabled||saving||blocked){done("Timers unavailable: save, safety lock or missing events.");return;}
 pending.ids=std::move(ids);pending.write=write;
 pending.label=label;pending.queued=true;
}
void begin(){
 pending.queued=false;
 auto h=getHook();
 Game io;
 if(!h.ready()||!io.connect()){done("Unrecognized story build or layout. No changes.");return;}
 if(pending.write&&!io.freeRoam()){done("Free roam required. No changes.");return;}
 pending.io=io;pending.cursor=io.base;
 pending.deadline=GetTickCount64()+30000;
 logline(std::string("RR4.2 ")+(pending.write?"reset ":"inspect ")+pending.label);
 say("Checking timers: "+pending.label);
}
void finish(){
 auto& r=pending;
 auto& io=r.io;
 if(r.roots.size()!=1){
  auto msg="No changes. Valid tables="+std::to_string(r.roots.size())+" candidates="+std::to_string(r.candidates);
  if(r.firstFailure)msg+=" first="+std::string(r.firstFailure);
  done(msg);return;
 }
 View view;
 auto h=getHook();
 if(saving||!h.ready()||(r.write&&!io.freeRoam())){
  done("State unavailable or changed. No changes.");return;
 }
 Diagnostic diagnostic;
 if(!capture(io,r.roots[0],view,diagnostic)){
  done("Recheck failed: "+diagnostic.describe());return;
 }
 auto check=[&](Word id,const timers::Site* row){
  auto d=h.read(id,live::discovered),c=h.read(id,live::cleared),n=h.read(id,live::hits);
  std::ostringstream s;
  s<<"RR4 owner="<<std::hex<<id<<" discovered="<<d<<" cleared="<<c<<" hits="<<n;
  if(row)s<<" status="<<row->status<<std::dec<<" cooldown="<<row->times.cooldown
          <<" recovery="<<row->times.recovery<<" restock="<<row->times.restock;
  else s<<" absent";
  logline(s.str());
  if(d=="?"||c=="?"||n=="?")return false;
  if(!row)return d=="no"&&c=="no"&&n=="0";
  return ((row->status&0x10)!=0)==(d=="yes")&&((row->status&0x800)!=0)==(c=="yes")&&
         (n=="0"||(row->status&0x80));
 };
 Plan plan;
 if(!prepare(view,r.ids,check,plan)){done("Target or progress mismatch. No changes.");return;}
 auto counts=std::to_string(plan.edits.size())+" of "+std::to_string(r.ids.size())+
             " sites with timers, "+std::to_string(plan.absent)+" unregistered.";
 if(!r.write||plan.edits.empty()){done("No changes. "+counts);return;}
 switch(timers::apply(io,view,plan)){
  case Result::verified:
   later={GetTickCount64()+2000,io,view.root,{}};
   for(auto& edit:plan.edits)later.changed.push_back(edit.before.id);
   done("Timer zeros verified for "+std::to_string(plan.edits.size())+" sites. Respawn unconfirmed.");break;
  case Result::cancelled:done("Target changed or not writable. No changes.");break;
  case Result::rolledBack:done("Timer write failed. Rollback verified.");break;
  case Result::uncertain:blocked=true;done("Unverified rollback. Avoid saving. Reload a backup.");break;
 }
}
using Clock=std::chrono::steady_clock;
void tick(void*,double){
 auto& r=pending;
 if(later.due&&GetTickCount64()>=later.due)verifyLater();
 if(r.queued){begin();return;}
 if(r.cursor && r.write && r.io.autosave()!=0){done("Save state changed. No changes.");return;}
 if(!r.cursor)return;
 if(!r.lines.empty()){
  // Keep logging outside the selection callback and bound log work per frame.
  for(int n=0;n<2&&!r.lines.empty();++n){logline(r.lines.front());r.lines.pop_front();}
  return;
 }
 if(GetTickCount64()>r.deadline){done("Timer check timed out. No changes.");return;}
 if(r.cursor==r.io.end){
  std::ostringstream stats;
  stats<<"RR4.2 scan frames="<<r.frames<<" peak_ms="<<std::fixed<<std::setprecision(3)<<r.peakMs;
  logline(stats.str());finish();return;
 }
 auto started=Clock::now();
 ++r.frames;
 if(GetTickCount64()>r.deadline){done("Timer check timed out. No changes.");return;}
 // Look only for adjacent Data and GangsData headers in writable game image data.
 auto& io=r.io;
 constexpr size_t block=64*1024;
 static std::array<unsigned char,block+sizeof(Table)> buf;
 for(int step=0;step<16&&r.cursor<io.end;++step){
  if(step&&Clock::now()-started>=std::chrono::microseconds(750))break;
  MEMORY_BASIC_INFORMATION info{};
  if(!VirtualQuery(reinterpret_cast<void*>(r.cursor),&info,sizeof info)){
   done("Image layout unavailable. No changes.");return;
  }
  Addr end=std::min(io.end,Addr(info.BaseAddress)+info.RegionSize);
  if(end<=r.cursor){done("Invalid image bounds. No changes.");return;}
  if(info.State!=MEM_COMMIT||(info.Protect!=PAGE_READWRITE&&info.Protect!=PAGE_WRITECOPY)){
   r.cursor=end;continue;
  }
  auto len=std::min(end-r.cursor,buf.size());
  if(!io.read(r.cursor,buf.data(),len)){done("Incomplete image read. No changes.");return;}
  for(size_t i=0;i<block&&i+sizeof(Table)<=len;i+=8){
   if(buf[i+24]!=15)continue;
   Table candidate{};
   std::memcpy(&candidate,buf.data()+i,sizeof candidate);
   if(!plausible(candidate))continue;
   if(++r.candidates>64){done("Too many candidate tables. No changes.");return;}
   View v;
   Diagnostic d;
   Audit audit;
   bool accepted=capture(io,r.cursor+i,v,d,&audit);
   if(accepted)r.roots.push_back(r.cursor+i);
   else if(!r.firstFailure)r.firstFailure=d.reason;
   std::ostringstream line;
   line<<"RR4.2 candidate="<<r.candidates<<" sites="<<candidate.sites.count<<"/"<<candidate.sites.capacity
       <<" gangs="<<candidate.gangs.count<<"/"<<candidate.gangs.capacity<<" "<<d.describe();
   r.lines.push_back(line.str());
   describeAudit(r,audit,accepted);
  }
  r.cursor+=std::min(block,len);
  if(!r.lines.empty())break;
 }
 r.peakMs=std::max(r.peakMs,std::chrono::duration<double,std::milli>(Clock::now()-started).count());
}
}
