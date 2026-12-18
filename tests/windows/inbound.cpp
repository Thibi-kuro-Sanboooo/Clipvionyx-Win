#include "incoming.hpp"
#include <fstream>
#include <iostream>
using namespace clipvionyx;
#define CHECK(...) do{if(!(__VA_ARGS__)){std::cerr<<__LINE__<<"\n";return 1;}}while(false)
int main(){
 CHECK(SUCCEEDED(CoInitializeEx(nullptr,COINIT_MULTITHREADED)));
 auto root=fs::absolute(fs::current_path()/L"受信 試験"/std::to_wstring(GetTickCount64()));
 fs::create_directories(root);
 auto png=root/L"合成.png",jpg=root/L"別.JPEG",log=root/L"資料.txt",bad=root/L"壊れ.png";
 auto image=dib32(9,5);auto p=encode(image,false),j=encode(image,true);
 atomic_save(png,p);atomic_save(jpg,j);atomic_save(log,{1,2,3});atomic_save(bad,{1,2,3,4});
 auto receipt=incoming::prepare({png.native(),jpg.native(),log.native(),png.native(),bad.native(),(root/L"ない").native()});
 CHECK(receipt.images==2&&receipt.metadata==1&&receipt.skipped==2&&receipt.duplicates==1);
 CHECK(std::get<Image>(receipt.entries[0]).bytes==p&&std::get<Image>(receipt.entries[1]).width==9);
 auto meta=std::get<Files>(receipt.entries[2]);CHECK(meta.items[0].path==utf8(log.native())&&meta.items[0].size==3&&meta.operation==Operation::unknown);
 CHECK(incoming::prepare({png.native()},[]{return true;}).entries.empty());
 auto dir=root/L"local";fs::create_directory(dir);Library library(dir);
 auto db=std::get<1>(open_store(utf8(dir.native()),&library));
 for(auto& v:receipt.entries)CHECK(db->append({1750000000000,0,"Clipvionyx Drop",Origin::drop,std::move(v)}).index()==1);
 CHECK(std::get<1>(db->usage()).images==2&&std::get<1>(db->usage()).files==1);
 CHECK(std::get<Image>(std::get<1>(db->read(1)).payload).bytes==p);
 CHECK(load_file(png)==p&&load_file(jpg)==j&&load_file(log)==Bytes({1,2,3}));
 // Do not depend on an interactive desktop or another application holding
 // the clipboard stable: the import path never writes the system clipboard.
 db.reset();CoUninitialize();return 0;
}
