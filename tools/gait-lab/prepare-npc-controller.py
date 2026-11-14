"""Build an isolated crowd server; do not alter the accepted player controller."""
from pathlib import Path
root=Path(__file__).resolve().parents[2]
source=root/'out/distributable-trials/hold'; dest=root/'out/distributable-trials/hold-npc';dest.mkdir(exist_ok=True)
s=(source/'review.cpp').read_text()
s=s.replace('unsigned frames=0;','unsigned frames=0;unsigned long long touched=0;')
s=s.replace('std::unordered_map<unsigned,std::unique_ptr<Actor>> actors;', 'std::unordered_map<unsigned,std::unique_ptr<Actor>> actors;unsigned long long lastPrune=0;')
s=s.replace('HOLD controller on loopback 5182; per-session actor state','HOLD NPC controller; isolated endpoint state')
s=s.replace('  if(!actors.count(r.session)){if(actors.size()>32)actors.clear();actors[r.session]=std::make_unique<Actor>(shared);}\n  auto& a=*actors[r.session];if(a.frames&&r.sequence<=a.previous.sequence)continue;', '''  const auto now=GetTickCount64();
  if(now-lastPrune>1000){for(auto it=actors.begin();it!=actors.end();){if(now-it->second->touched>30000)it=actors.erase(it);else ++it;}lastPrune=now;}
  // Each game actor owns one socket. A session reset replaces only that
  // socket's controller; it cannot clear the whole crowd as the old cap did.
  const unsigned key=sender.sin_port;
  auto found=actors.find(key);
  if(found==actors.end()){
   if(actors.size()>=256){auto oldest=actors.begin();for(auto it=actors.begin();it!=actors.end();++it)if(it->second->touched<oldest->second->touched)oldest=it;actors.erase(oldest);}
   found=actors.emplace(key,std::make_unique<Actor>(shared)).first;
  }else if(found->second->frames&&found->second->previous.session!=r.session)found->second=std::make_unique<Actor>(shared);
  auto& a=*found->second;a.touched=now;if(a.frames&&r.sequence<=a.previous.sequence)continue;''')
s=s.replace(' if(bind(sock,',' int buffer=1024*1024;setsockopt(sock,SOL_SOCKET,SO_RCVBUF,(char*)&buffer,sizeof(buffer));\n if(bind(sock,')
(dest/'review.cpp').write_text(s)
header=(source/'original-controller.hpp').read_text().replace(' database_save_matching_features(db,"resources/features.bin");',' // NPC server reads shared accepted assets without rewriting features.')
(dest/'original-controller.hpp').write_text(header)
(dest/'CMakeLists.txt').write_text((source/'CMakeLists.txt').read_text().replace('hold-controller','hold-npc-controller'))
print(dest)
