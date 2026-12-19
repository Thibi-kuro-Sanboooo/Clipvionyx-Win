#include "../../src/windows/drop_policy.hpp"
#include <iostream>
using namespace clipvionyx::drop_policy;
#define TEST(...) do{if(!(__VA_ARGS__)){std::cerr<<"line "<<__LINE__<<"\n";return 1;}}while(false)
int main(){
 TEST(path(L"D:\\資料\\A b.PNG"));TEST(path(L"Z:\\X"));
 for(auto p:{L"",L"x",L"C:\\",L"C:foo",L"C:\\..\\x",L"C:\\a\\",L"C:\\\\x",L"C:\\.\\x",L"C:\\bad.\\x",L"\\\\nas\\dir",L"\\\\?\\C:\\x",L"C:\\x:ads",L"C:\\<>",L"C:\\com1.txt",L"C:\\Lpt³",L"C:\\NUL .tmp",L"C:\\conout$",L"C:\\x\\/b",L"C:\\a\nx"})TEST(!path(p));
 TEST(!path(std::wstring(L"C:\\")+std::wstring(256,L'a')));
 const wchar_t inputs[]={L'a',0,L'b',0,0};TEST(unpack(inputs).size()==2);
 TEST(unpack(std::span(inputs).first(4)).empty());
 std::wstring many;for(int i=0;i<33;++i){many+=L'x';many+=wchar_t(0);}many+=wchar_t(0);
 TEST(unpack(many).empty());TEST(unpack(std::span(many).first(0)).empty());
 TEST(sameFile(1,2,3,1,2,3)&&!sameFile(1,2,3,1,2,4)&&!sameFile(1,0,0,1,0,0)&&!sameFile(1,2,3,2,2,3));
 TEST(type(L"Pic.JPEG")==Type::jpeg&&type(L".PnG")==Type::png&&type(L"声.zip")==Type::metadata);
 TEST(type(L"pic.png.txt")==Type::metadata);
 TEST(type(L"PHOTO.BmP")==Type::bmp&&type(L"PHOTO.GIF")==Type::gif);
 TEST(type(L"photo.tif")==Type::tiff&&type(L"photo.TIFF")==Type::tiff);
 TEST(type(L"photo.WebP")==Type::webp&&type(L"photo.AVIF")==Type::avif&&type(L"a.jfif")==Type::jpeg&&type(L"x.svgz")==Type::unsupportedImage);
 TEST(type(L"photo.BMP.zip")==Type::metadata);
 TEST(dimensions(4000,2000)&&!dimensions(4001,2000)&&!dimensions(0,1)&&!dimensions(UINT32_MAX,UINT32_MAX));
 TEST(fits(0,total_bytes)&&!fits(1,total_bytes)&&!fits(UINT64_MAX,1)&&!fits(0,total_bytes+1));
}
