#pragma once
#include "rapidfire_capture.h"
namespace rapidfire::catalog {
template<class Read> std::string text(Read& read, uint64_t a) {
 unsigned char b[96]{}; if(!read(a,b,sizeof b))return {};
 uint32_t n; memcpy(&n,b+20,4); if(b[1]!=6 || !n || n>70)return {};
 return std::string((char*)b+24,n);
}
template<class Read> bool rows(Read& read,uint64_t table,uint64_t& cooldown,double& value,double& damage) {
 unsigned char h[32]{};if(!read(table,h,32)||h[1]!=7||h[7]>7)return false;
 uint64_t node;memcpy(&node,h+24,8);std::vector<unsigned char>b(32ull<<h[7]);
 if(!read(node,b.data(),b.size()))return false;bool range=false;cooldown=0;damage=0;
 for(size_t i=0;i<b.size();i+=32){uint64_t key;uint32_t vt,kt;double v;
 memcpy(&key,&b[i+16],8);memcpy(&vt,&b[i+12],4);memcpy(&kt,&b[i+28],4);memcpy(&v,&b[i],8);
 if(vt!=3||(kt&15)!=6||!std::isfinite(v))continue;
 auto name=text(read,key);if(name=="Cooldown"&&v>=0&&v<=5){cooldown=node+i;value=v;}
 if(name=="Range"&&v>0&&v<=10000)range=true;if(name=="Damage"&&v>0&&v<1000)damage=v;
 }return cooldown&&range&&damage>0;
}
template<class Read> int find(HANDLE process,Read& read,const std::vector<std::string>& names,std::vector<capture::Want>& wants,const std::atomic<bool>* on){
 int found=0;
 tables::walk(process,read,on,[&](uint64_t at,const uint8_t*b,size_t n,size_t from){
 if(found)return;
 for(size_t p=(from+7)&~size_t(7);p+32<=n;p+=8){
 if(b[p+1]!=7||b[p+7]<2||b[p+7]>7)continue;
 uint64_t node;memcpy(&node,b+p+24,8);std::vector<uint8_t> entries(32ull<<b[p+7]);if(!read(node,entries.data(),entries.size()))continue;
 struct Row{std::string name;uint64_t cd;double value,damage;};std::vector<Row> rows_found;
 for(size_t i=0;i<entries.size();i+=32){uint32_t vt,kt;uint64_t table,key;
 memcpy(&vt,&entries[i+12],4);memcpy(&kt,&entries[i+28],4);if(vt!=7||(kt&15)!=6)continue;
 memcpy(&table,&entries[i],8);memcpy(&key,&entries[i+16],8);auto name=text(read,key);
 if(name!="Uzi"&&name!="Tactical Shotgun"&&name!="Silencer"&&name!="Sniper"&&name!="Shotgun"&&name!="Revolver"&&name!="Double Barrel")continue;
 uint64_t cd=0;double v=0,d=0;if(rows(read,table,cd,v,d))rows_found.push_back({name,cd,v,d});
 }
 if(rows_found.size()<7)continue;
 for(size_t i=0;i<wants.size();++i)if(!wants[i].first)for(auto&r:rows_found)if(r.name==names[i]){wants[i].first=r.cd;wants[i].cooldown=r.value;wants[i].damage=r.damage;wants[i].layout=2;++found;break;}
 if(found)return;
 }
 });return found;
}
}
