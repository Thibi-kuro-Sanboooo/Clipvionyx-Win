#include "../../src/windows/backup_generations.hpp"
#include <iostream>
using namespace clipvionyx::generations;
#define TEST(x) do{if(!(x)){std::cerr<<__LINE__<<'\n';return 1;}}while(false)
int main(){
  TEST(stamp(L"Backup-1800000000000")==1800000000000LL);
  for(auto x:{L"Backup-12",L"Backup-000000000000x",L"../Backup-1800000000000",L"Restored-1800000000000",L"pending-1800000000000",L"Backup-1800000000000/"})TEST(!stamp(x));
  for(unsigned c=0;c<5;c++)for(unsigned s=0;s<5;s++){Policy p{c,s};auto o=Policy::parse(p.encode());TEST(o&&o->countIndex==c&&o->sizeIndex==s);}
  for(auto x:{"","4 5\n","1 2\r\n","3 -2","1 1\nX"})TEST(!Policy::parse(x));
  Limits unrestricted{}, limit{3,1024};
  TEST(unrestricted.permits(100,UINT64_MAX,50));
  TEST(limit.permits(2,768,256)&&!limit.permits(3,768,256)&&!limit.permits(2,768,257));
  TEST(!limit.permits(1,UINT64_MAX,10)&&!limit.permits(1,10,UINT64_MAX));
  std::cout<<"generation identifiers, policy round trip, capacity/count boundaries, no-wrap verified\n";
}
