#include "incoming.hpp"
#include "tools.hpp"
#include <fstream>
#include <iostream>
#include "private_clipboard.inc"
using namespace clipvionyx;
#define CHECK(...) do{if(!(__VA_ARGS__)){std::cerr<<__LINE__<<"\n";return 1;}}while(false)
int main(){
 CHECK(SUCCEEDED(CoInitializeEx(nullptr,COINIT_MULTITHREADED)));
 auto root=fs::absolute(fs::current_path()/L"受信 試験"/std::to_wstring(GetTickCount64()));
 fs::create_directories(root);
 auto png=root/L"合成.png",jpg=root/L"別.JPEG",log=root/L"資料.txt",bad=root/L"壊れ.png";
 auto image=dib32(9,5);auto p=encode(image,false),j=encode(image,true);
 atomic_save(png,p);atomic_save(jpg,j);atomic_save(log,{1,2,3});atomic_save(bad,{1,2,3,4});
 // Locally generated 24-bit BMP, 2x1 bottom-up; red then green.
 const Bytes bitmap={'B','M',62,0,0,0,0,0,0,0,54,0,0,0,40,0,0,0,2,0,0,0,1,0,0,0,1,0,24,0,
  0,0,0,0,8,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,255,0,255,0,0,0};
 const auto bmp=root/L"合成.BMP", badBmp=root/L"bad.bmp", unk=root/L"未対応.webp";
 atomic_save(bmp,bitmap);atomic_save(badBmp,p);atomic_save(unk,{1,2,3,4});
 auto receipt=incoming::prepare({png.native(),jpg.native(),log.native(),png.native(),bad.native(),(root/L"ない").native(),bmp.native(),badBmp.native(),unk.native(),bmp.native()});
 CHECK(receipt.images==3&&receipt.metadata==1&&receipt.skipped==4&&receipt.duplicates==2&&receipt.preview.size()==10);
 CHECK(std::get<Image>(receipt.entries[0]).bytes==p&&std::get<Image>(receipt.entries[1]).width==9);
 auto meta=std::get<Files>(receipt.entries[2]);CHECK(meta.items[0].path==utf8(log.native())&&meta.items[0].size==3&&meta.operation==Operation::unknown);
 CHECK(incoming::prepare({png.native()},[]{return true;}).entries.empty());
 // A V5 bitfield BMP with explicit alpha, one semi-transparent RGBA pixel.
 BITMAPV5HEADER vh{};vh.bV5Size=sizeof(vh);vh.bV5Width=1;vh.bV5Height=-1;vh.bV5Planes=1;
 vh.bV5BitCount=32;vh.bV5Compression=BI_BITFIELDS;vh.bV5SizeImage=4;vh.bV5CSType=LCS_sRGB;
 vh.bV5RedMask=0xff0000;vh.bV5GreenMask=0xff00;vh.bV5BlueMask=0xff;vh.bV5AlphaMask=0xff000000;
 BITMAPFILEHEADER fh{};fh.bfType=0x4d42;fh.bfOffBits=sizeof(fh)+sizeof(vh);fh.bfSize=fh.bfOffBits+4;
 Bytes alpha(fh.bfSize);memcpy(alpha.data(),&fh,sizeof(fh));memcpy(alpha.data()+sizeof(fh),&vh,sizeof(vh));
 alpha[fh.bfOffBits+2]=255;alpha[fh.bfOffBits+3]=128;
 const auto v5=root/L"透過.bmp";atomic_save(v5,alpha);
 auto av=incoming::prepare({v5.native()});CHECK(av.images==1&&av.metadata==0);
 const auto ap=raster(std::get<Image>(av.entries.front()));CHECK(ap.bytes[42]==255&&ap.bytes[43]==128);
 auto other=root/L"別";fs::create_directory(other);auto otherBmp=other/bmp.filename();atomic_save(otherBmp,bitmap);
 CHECK(incoming::prepare({bmp.native(),otherBmp.native()}).images==2); // distinct file IDs, same name
 CHECK(incoming::prepare({bmp.native()}).images==1); // separate intentional drop
 auto huge=root/L"大.bmp";atomic_save(huge,bitmap);fs::resize_file(huge,drop_policy::max_bytes+1);
 auto ov=incoming::prepare({huge.native()});CHECK(!ov.images&&!ov.metadata&&ov.skipped==1);
 auto fakeGif=root/L"非対応.gif";atomic_save(fakeGif,p);
 CHECK(incoming::prepare({fakeGif.native()}).skipped==1);
 const auto owned=std::get<Image>(receipt.entries.back());
 CHECK(owned.format==Encoding::png&&owned.width==2&&owned.height==1);
 const auto rgb=raster(owned); CHECK(rgb.bytes[42]==255&&rgb.bytes[45]==255);
 CHECK(load_file(bmp)==bitmap);
 // Move only this test's synthetic original out of the way, after staging.
 fs::rename(bmp,root/L"moved-fixture");
 auto dir=root/L"local";fs::create_directory(dir);Library library(dir);
 auto db=std::get<1>(open_store(utf8(dir.native()),&library));
 for(auto& v:receipt.entries)CHECK(db->append({1750000000000,0,"Clipvionyx Drop",Origin::drop,std::move(v)}).index()==1);
 CHECK(std::get<1>(db->usage()).images==3&&std::get<1>(db->usage()).files==1);
 CHECK(std::get<Image>(std::get<1>(db->read(1)).payload).bytes==p);
 CHECK(load_file(png)==p&&load_file(jpg)==j&&load_file(log)==Bytes({1,2,3}));
 // Do not depend on an interactive desktop or another application holding
 // the clipboard stable: the import path never writes the system clipboard.
 db.reset();db=std::get<1>(open_store(utf8(dir.native()),&library));
 CHECK(std::get<Image>(std::get<1>(db->read(4)).payload).bytes==owned.bytes);
 backupData(dir,false);backupData(dir,true);
 bool restored=false;for(auto& e:fs::directory_iterator(root))if(e.path().filename().wstring().starts_with(L"Restored-")){
   Library copy(e.path()/L"data");auto restoredDb=std::get<1>(open_store(utf8(copy.dir.native()),&copy));
   auto fromRestore=std::get<1>(restoredDb->read(4)).payload;
   CHECK(std::get<Image>(fromRestore).bytes==owned.bytes);
   CHECK(publish((HWND)1,fromRestore));auto copied=capture((HWND)1,45,{});
   const auto copiedImage=std::get<Image>(std::get<Event>(copied).payload);
   CHECK(copiedImage.format==Encoding::dib&&raster(copiedImage).bytes==rgb.bytes);
   auto& retained=std::get<Image>(fromRestore);
   CHECK(retained.original&&retained.original->bytes==bitmap);
   auto rawHandle=fixture::get(RegisterClipboardFormatW(L"image/bmp"));CHECK(rawHandle);
   auto* raw=static_cast<const BYTE*>(GlobalLock(rawHandle));CHECK(raw&&GlobalSize(rawHandle)>=bitmap.size()&&std::equal(bitmap.begin(),bitmap.end(),raw));GlobalUnlock(rawHandle);
   fixture::clear();restored=true;
 }
 CHECK(restored);db.reset();
 for(auto f:{L"rotated.jpe",L"one.jfif",L"one.gif",L"two.apng",L"two.gif",L"two.tiff",L"multi.ico",L"one.webp",L"two.webp",L"one.avif",L"rect.svg",L"one.dib"}){
   const auto fixturePath=fs::path(wide(R13_FIXTURES))/f;CHECK(fs::is_regular_file(fixturePath));auto raw=load_file(fixturePath);
   auto to=root/f;atomic_save(to,raw);auto a=incoming::prepare({to.wstring()});
   bool optional=to.extension()==L".webp"||to.extension()==L".avif";
   if(optional&&a.missingCodecs==1){CHECK(!a.images&&a.skipped==1);std::wcout<<f<<L": codec missing"<<std::endl;continue;}
   CHECK(a.images==1&&!a.skipped);auto im=std::get<Image>(a.entries[0]);if(to.stem()==L"rotated")CHECK(im.width==24&&im.height==32);CHECK(im.original&&im.original->bytes==raw);
   std::wcout<<f<<L": decoded "<<im.width<<L"x"<<im.height<<L" frames="<<im.original->frames<<std::endl;
   const bool multi=to.stem()==L"two"||to.stem()==L"multi";CHECK(im.original->frames==(multi?2u:1u));
   fixture::clear();CHECK(publish((HWND)1,im));if(multi)CHECK(!fixture::available(CF_DIB)&&!fixture::available(CF_DIBV5));
   fixture::clear();
 }
 fixture::owner=(HWND)1;CHECK(publish_exported_file((HWND)1,bmp.wstring(),45));
 CHECK(std::get<Skip>(capture((HWND)1,45,{}))==Skip::ignored);fixture::clear();
 CoUninitialize();return 0;
}
