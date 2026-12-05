#pragma once
#include <Windows.h>
#include <cstdint>
#include <cstring>

// Test-only helper. Call exclusively on the existing verified game-thread tick,
// inside its SEH boundary. No desktop input, broad callback execution or UI writes.
namespace fpa::game_test_menu {
inline bool read(std::uintptr_t address,void* output,SIZE_T bytes){SIZE_T got{};return address&&ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<void*>(address),output,bytes,&got)&&got==bytes;}
inline unsigned word(std::uintptr_t address){unsigned value{};read(address,&value,sizeof(value));return value;}
inline bool equals(unsigned address,const char* expected){char buffer[512]{};const auto size=std::strlen(expected)+1;return size<=sizeof(buffer)&&read(address,buffer,size)&&std::memcmp(buffer,expected,size)==0;}
inline bool signature(std::uintptr_t address,const unsigned char* expected,SIZE_T size){unsigned char buffer[32]{};return size<=sizeof(buffer)&&read(address,buffer,size)&&std::memcmp(buffer,expected,size)==0;}

inline bool acknowledgeKnownNotice(){
 // Native signatures verified against installed Fallout3 1.7.0.3 and decomp
 // 6694D0 keyboard handler's list selection + 669C30 normal button event.
 static const unsigned char clickBytes[]{0x8B,0x44,0x24,0x08,0x85,0xC0,0x8B,0x54,0x24,0x04,0x75,0x09,0x83,0xFA,0x04,0x77};
 static const unsigned char selectBytes[]{0x8B,0x44,0x24,0x08,0x8B,0x54,0x24,0x04,0x50,0x52,0xE8,0x51,0xFF,0xFF,0xFF,0x85};
 if(!signature(0x669C30,clickBytes,sizeof(clickBytes))||!signature(0x63DCC0,selectBytes,sizeof(selectBytes)))return false;
 unsigned char visible{};if(!read(0x11797C4,&visible,1)||!visible)return false;
 const auto menu=word(0x1076CEC),index=word(0x1076CF0),count=word(0xF6B1A4),array=word(0xF6B1A0);
 if(!menu||!array||count>64||index>=count||word(menu)!=0xE0706C||word(menu+0x3C)!=0xE04FD8)return false;
 if(word(0xE0706C+12)!=0x669C30||word(0xE04FD8+0x14)!=0x63DCC0)return false;
 const auto entry=word(array+index*4);unsigned fields[12]{};
 if(!entry||!read(entry,fields,sizeof(fields))||fields[10]!=0x51E270||fields[11]!=0x17||!equals(fields[5],"OK;"))return false;
 const bool pointLookout=equals(fields[2],"Point Lookout")&&equals(fields[3],"A riverboat has docked at the mouth of the Potomac, carrying trade from the distant peninsula of Point Lookout. \r\n\r\nThe captain offers passage to Point Lookout for any mercenary, treasure hunter, or adventurer looking to explore the new land.");
 const bool fastTravel=equals(fields[2],"Fast Travel")&&equals(fields[3],"You have discovered several locations. You can fast travel back to discovered locations using the World Map in your Pip-Boy.");
 if(!pointLookout&&!fastTravel)return false;
 const auto tile=reinterpret_cast<unsigned(__thiscall*)(void*,int,int)>(0x63DCC0)(reinterpret_cast<void*>(menu+0x3C),0,0);
 if(!tile||word(0x1076CEC)!=menu||word(0x1076CF0)!=index||word(array+index*4)!=entry)return false;
 // Exactly the normal button click (id6) using the native list's first tile.
 // The handler invokes its own callback, closes this entry and advances its queue.
 reinterpret_cast<void(__thiscall*)(void*,unsigned,unsigned)>(0x669C30)(reinterpret_cast<void*>(menu),6,tile);
 return true;
}
}
