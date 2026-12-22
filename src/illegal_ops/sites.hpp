#pragma once
#include <cstdint>
#include <iterator>
namespace ops {
struct Point { const char* id; const char* name; uint32_t owner; double x,y; };
constexpr Point points[]={
 {"june","June Warehouse",0x3953cce8,-6502,3562},
 {"brooks","Brooks Boatworks",0x56e1500e,-6565,4334},
 {"stash","Stash House",0x4a01380e,-6364,4323},
 {"kingpin","Kingpin Bowling",0xab25ee93,-6393,3223},
 {"cascara","La Cascara Motel",0xd07a0139,-6878,3955},
 {"fishing","Fishing Shacks",0x2e7a0f25,-4503,-4431},
 {"sunrise","Sunrise RV Park",0x96c8a5c5,-3477,-4494},
 {"manatee","Manatee Motel",0x0043448f,-3009,-4114}
};
constexpr int count=int(std::size(points));
}
