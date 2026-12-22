#pragma once
#include <array>
#include <cstring>
#include <iomanip>
#include <set>

namespace live {
constexpr uint64_t valid=0xE368BC003B701E68ULL, boolean=0x518C0B70EE4A192DULL, integer=0x37FD10C1898043D5ULL;
constexpr uint32_t build=1794606036;
constexpr uint32_t discovered=0xc0e2f2f6, cleared=0x7b9f9321, hits=0x5ed90554;

struct Hook {
 uint32_t (*version)();
 bool (*known)();
 int (*scripts)(uint32_t*,uint32_t*,int);
 int (*exists)(uint64_t);
 void (*init)(uint64_t);
 void (*push)(uint64_t);
 uint64_t* (*call)();

 bool ready() const {
  return version&&known&&scripts&&exists&&init&&push&&call &&
         version()==build && known() && exists(valid)&&exists(boolean)&&exists(integer);
 }
 bool query(uint64_t native,uint64_t* key,uint64_t* out=nullptr) const {
  init(native);
  push(reinterpret_cast<uintptr_t>(key));
  if(out)push(reinterpret_cast<uintptr_t>(out));
  auto result=call();
  return result && uint32_t(result[0])!=0;
 }
 std::string read(uint32_t owner,uint32_t stat) const {
  alignas(16) uint64_t key[4]={stat,owner,0,0};
  alignas(16) uint64_t value[2]={};
  if(!query(valid,key)||!query(stat==hits?integer:boolean,key,value))return "?";
  auto n=uint32_t(value[0]);
  if(stat==hits)return n<=INT32_MAX?std::to_string(n):"?";
  return n==0?"no":n==1?"yes":"?";
 }
};

}
