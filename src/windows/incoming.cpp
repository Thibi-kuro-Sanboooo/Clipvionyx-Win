#include "incoming.hpp"
#include "../core/database.hpp"
#include <shellapi.h>
#include <shlobj.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <algorithm>
#include <array>
#include <cstring>
namespace clipvionyx::incoming {
using detail::require;
using Microsoft::WRL::ComPtr;
namespace pol=drop_policy;
namespace {
FORMATETC filesFormat(){return {CF_HDROP,nullptr,DVASPECT_CONTENT,-1,TYMED_HGLOBAL};}
class Target final : public IDropTarget {
 long refs=1;
 bool offered=false;
 std::function<bool()> allowed;
 std::function<bool(std::vector<std::wstring>)> receive;
 public:
 Target(decltype(allowed) a,decltype(receive) r):allowed(std::move(a)),receive(std::move(r)){}
 HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id,void** out) override {
  if(!out)return E_POINTER;
  *out=nullptr;
  if(!IsEqualIID(id,IID_IUnknown)&&!IsEqualIID(id,IID_IDropTarget))return E_NOINTERFACE;
  *out=static_cast<IDropTarget*>(this);AddRef();return S_OK;
 }
 ULONG STDMETHODCALLTYPE AddRef() override{return InterlockedIncrement(&refs);}
 ULONG STDMETHODCALLTYPE Release() override {auto n=InterlockedDecrement(&refs);if(!n)delete this;return n;}
 HRESULT STDMETHODCALLTYPE DragEnter(IDataObject* obj,DWORD,POINTL,DWORD* effect) override {
  if(!effect)return E_POINTER;auto f=filesFormat();
  offered=obj&&allowed()&&obj->QueryGetData(&f)==S_OK;
  return DragOver(0,{},effect);
 }
 HRESULT STDMETHODCALLTYPE DragOver(DWORD,POINTL,DWORD* effect) override{
  if(!effect)return E_POINTER; *effect=offered&&allowed()?(*effect&DROPEFFECT_COPY):DROPEFFECT_NONE;return S_OK;
 }
 HRESULT STDMETHODCALLTYPE DragLeave() override {offered=false;return S_OK;}
 HRESULT STDMETHODCALLTYPE Drop(IDataObject* obj,DWORD,POINTL,DWORD* effect) override {
  if(!effect)return E_POINTER;
  bool ok=offered&&allowed()&&(*effect&DROPEFFECT_COPY);offered=false;*effect=DROPEFFECT_NONE;
  if(!ok||!obj)return S_OK;
  try {
   auto f=filesFormat(); STGMEDIUM m{};
   if(FAILED(obj->GetData(&f,&m)))return S_OK;
   struct Free{STGMEDIUM& m;~Free(){ReleaseStgMedium(&m);}} free{m};
   if(m.tymed!=TYMED_HGLOBAL||!m.hGlobal||GlobalSize(m.hGlobal)>128u*1024)return S_OK;
   auto n=GlobalSize(m.hGlobal);auto ptr=static_cast<const BYTE*>(GlobalLock(m.hGlobal));
   if(!ptr)return S_OK;
   struct Unlock {HGLOBAL h;~Unlock(){GlobalUnlock(h);}} unlock{m.hGlobal};
   DROPFILES header{};
   std::vector<std::wstring> paths;
   if(n>=sizeof(header)){
    memcpy(&header,ptr,sizeof(header));
    if(header.fWide&&header.pFiles>=sizeof(header)&&header.pFiles<=n&&
       (n-header.pFiles)%sizeof(wchar_t)==0){
     std::vector<wchar_t> buffer((n-header.pFiles)/sizeof(wchar_t));
     if(!buffer.empty())memcpy(buffer.data(),ptr+header.pFiles,n-header.pFiles);
     paths=pol::unpack(buffer);
    }
   }
   if(allowed()&&receive(std::move(paths)))*effect=DROPEFFECT_COPY;
  } catch (...) {return E_FAIL;}
  return S_OK;
 }
};
struct File {
 HANDLE h=INVALID_HANDLE_VALUE;
 explicit File(HANDLE handle):h(handle){}
 File(File&& other) noexcept:h(other.h){other.h=INVALID_HANDLE_VALUE;}
 File(const File&)=delete;
 ~File(){if(h!=INVALID_HANDLE_VALUE)CloseHandle(h);}
};
bool ordinary(DWORD attrs){
 return (attrs&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DEVICE|FILE_ATTRIBUTE_OFFLINE|
               0x00040000u|0x00400000u))==0; // no cloud recall on open or data
}
File checked(const std::wstring& p,DWORD access,bool directory) {
 File file(CreateFileW(p.c_str(),access,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,
                      FILE_FLAG_OPEN_REPARSE_POINT|FILE_FLAG_BACKUP_SEMANTICS,nullptr));
 BY_HANDLE_FILE_INFORMATION info{};
 require(file.h!=INVALID_HANDLE_VALUE&&GetFileType(file.h)==FILE_TYPE_DISK&&
         GetFileInformationByHandle(file.h,&info)&&ordinary(info.dwFileAttributes),Error::denied);
 if(directory)require((info.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)!=0,Error::denied);
 return file;
}
using Identity=std::array<DWORD,3>;
struct Duplicate{};
Payload readOne(const std::wstring& p,std::uint64_t used,const std::function<bool()>& cancelled,
                const std::vector<Identity>& prior,Identity& id) {
 require(pol::path(p)&&GetDriveTypeW(p.substr(0,3).c_str())==DRIVE_FIXED,Error::denied);
 // Hold each ancestor without FILE_SHARE_DELETE until the actual leaf handle
 // is acquired. Reject reparse points and offline/recall placeholders.
 std::vector<File> dirs;
 for(auto i=p.find(L'\\',3);i!=p.npos;i=p.find(L'\\',i+1))
   dirs.emplace_back(checked(p.substr(0,i),FILE_READ_ATTRIBUTES,true));
 auto name=p.substr(p.rfind(L'\\')+1);
 auto kind=pol::type(name);
 auto meta=checked(p,FILE_READ_ATTRIBUTES,false); BY_HANDLE_FILE_INFORMATION info{};
 require(GetFileInformationByHandle(meta.h,&info),Error::denied);
 id={info.dwVolumeSerialNumber,info.nFileIndexHigh,info.nFileIndexLow};
 if((id[1]||id[2])&&std::find(prior.begin(),prior.end(),id)!=prior.end())throw Duplicate{};
 auto folder=bool(info.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY);
 auto size=(std::uint64_t(info.nFileSizeHigh)<<32)|info.nFileSizeLow;
 if(kind==pol::Type::metadata||folder) {
   auto path=utf8(p), title=utf8(name);require(!path.empty()&&!title.empty(),Error::invalid);
   return Files{Operation::unknown,{{path,title,folder?FileType::folder:FileType::file,
                  folder?std::nullopt:std::optional<std::uint64_t>{size}}}};
 }
 require(kind!=pol::Type::unsupportedImage,Error::unsupported);
 require(size>=4,Error::invalid);
 require(size<=pol::max_bytes&&pol::fits(size,used),Error::full);
 // Writers must not mutate the bytes between preview and commit. Only
 // supported image candidates are opened for content; confirm their signature.
 File binary(CreateFileW(p.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,
                         FILE_FLAG_OPEN_REPARSE_POINT|FILE_FLAG_SEQUENTIAL_SCAN,nullptr));
 BY_HANDLE_FILE_INFORMATION verified{};
 LARGE_INTEGER length{};
 require(binary.h!=INVALID_HANDLE_VALUE&&GetFileType(binary.h)==FILE_TYPE_DISK&&
         GetFileInformationByHandle(binary.h,&verified)&&ordinary(verified.dwFileAttributes)&&
         !(verified.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)&&
         pol::sameFile(info.dwVolumeSerialNumber,info.nFileIndexHigh,info.nFileIndexLow,
                       verified.dwVolumeSerialNumber,verified.nFileIndexHigh,verified.nFileIndexLow)&&
         GetFileSizeEx(binary.h,&length)&&length.QuadPart>=0&&
         std::uint64_t(length.QuadPart)==size,Error::denied);
 BYTE sig[4]{}; DWORD got{};
 require(ReadFile(binary.h,sig,4,&got,nullptr)&&got==4,Error::io);
 bool png=kind==pol::Type::png;
 const CLSID* cls=nullptr; bool signature=false;
 switch(kind){
 case pol::Type::png: cls=&CLSID_WICPngDecoder;signature=!memcmp(sig,"\x89PNG",4);break;
 case pol::Type::jpeg: cls=&CLSID_WICJpegDecoder;signature=sig[0]==0xff&&sig[1]==0xd8&&sig[2]==0xff;break;
 case pol::Type::bmp: cls=&CLSID_WICBmpDecoder;signature=sig[0]=='B'&&sig[1]=='M';break;
 default:throw Failure{Error::unsupported};
 }
 require(signature,Error::invalid);
 require(!cancelled||!cancelled(),Error::denied);
 Bytes bytes(size,0);memcpy(bytes.data(),sig,4);
 require(ReadFile(binary.h,bytes.data()+4,DWORD(size-4),&got,nullptr)&&got==size-4,Error::io);
 ComPtr<IWICImagingFactory> wic; ComPtr<IWICStream> stream;
 ComPtr<IWICBitmapDecoder> dec; ComPtr<IWICBitmapFrameDecode> frame; ComPtr<IWICFormatConverter> cv;
 auto check=[](HRESULT hr){require(SUCCEEDED(hr),Error::invalid);};
 check(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&wic)));
 check(wic->CreateStream(&stream));check(stream->InitializeFromMemory(bytes.data(),DWORD(bytes.size())));
 // Fixed platform codec, no arbitrary/shell handlers or auto-download.
 require(SUCCEEDED(CoCreateInstance(*cls,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&dec))),Error::unsupported);
 check(dec->Initialize(stream.Get(),WICDecodeMetadataCacheOnDemand));
 check(dec->GetFrame(0,&frame));UINT w=0,h=0;check(frame->GetSize(&w,&h));
 auto rasterBytes=40+uint64_t(w)*h*4;
 require(pol::dimensions(w,h)&&pol::fits(png?size:rasterBytes,used),Error::full);
 auto decoded=dib32(w,h);check(wic->CreateFormatConverter(&cv));
 check(cv->Initialize(frame.Get(),GUID_WICPixelFormat32bppBGRA,WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom));
 check(cv->CopyPixels(nullptr,w*4,w*h*4,decoded.bytes.data()+40));
 if(kind==pol::Type::jpeg)return decoded; // unchanged JPEG storage
 if(!png){
   if(cancelled&&cancelled())throw Failure{Error::denied};
   auto compressed=encodeImportPng(std::move(decoded));
   require(pol::fits(compressed.size(),used),Error::full);
   auto im=parse_image(compressed,Encoding::png);
   require(im&&im->width==w&&im->height==h,Error::invalid);
   return std::move(*im);
 }
 auto im=parse_image(bytes,Encoding::png);require(im&&im->width==w&&im->height==h,Error::invalid);return std::move(*im);
}
} // namespace
bool Registration::bind(HWND w,std::function<bool()> a,std::function<bool(std::vector<std::wstring>)> r) {
 if(hwnd)return false;
 auto t=new Target(std::move(a),std::move(r));auto hr=RegisterDragDrop(w,t);t->Release();
 if(FAILED(hr))return false;hwnd=w;return true;
}
Batch prepare(const std::vector<std::wstring>& paths,const std::function<bool()>& cancelled) {
 Batch b;std::vector<std::wstring> seen;std::vector<Identity> ids;std::uint64_t used=0;
 if(paths.empty()||paths.size()>pol::max_items)return b;
 for(auto& p:paths){
  if(cancelled&&cancelled())return {};
  auto name=p.substr(p.rfind(L'\\')+1);
  auto duplicate=[&]{++b.duplicates;b.preview.push_back({name,L"重複のため除外"});};
  if(std::any_of(seen.begin(),seen.end(),[&](auto& v){return v==p;})){duplicate();continue;}
  seen.push_back(p);
  try {
   Identity id{};auto entry=readOne(p,used,cancelled,ids,id);ids.push_back(id);
   if(auto im=std::get_if<Image>(&entry)){used+=im->bytes.size();++b.images;}else ++b.metadata;
   b.preview.push_back({name,std::holds_alternative<Image>(entry)?L"画像本体 → 画像履歴":L"パス情報のみ → ファイル履歴"});
   b.entries.push_back(std::move(entry));
  } catch(const Duplicate&){duplicate();}
  catch(const Failure& e){++b.skipped;
    const wchar_t* reason=e.code==Error::full?L"画像サイズ・画素数・合計の上限":
       e.code==Error::denied?L"パス・アクセス権・配置が対象外":
       e.code==Error::unsupported?L"未対応の画像形式、または標準コーデックなし":
       e.code==Error::invalid?L"形式が一致しないか画像が破損":L"読み取りまたは画像変換に失敗";
    b.preview.push_back({name,L"保存しません："+std::wstring(reason)});
  }
 }
 return b;
}
}
