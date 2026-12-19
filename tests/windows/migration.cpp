#include "tools.hpp"
#include "image_shelf_io.hpp"
#include "../../src/core/assets.hpp"
#include <objbase.h>
#include <cstdio>
using namespace clipvionyx;
#define CHECK(test)                                                            \
  if (!(test)) {                                                               \
    printf("failed at %d\n", __LINE__);                                        \
    return __LINE__;                                                           \
  }
int main() {
  CHECK(SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED)));
  auto root =
      fs::current_path() / L"世代管理 𠮷📎" / L"media-test" / std::to_wstring(GetTickCount64());
  auto dir = root / L"data";
  fs::create_directories(dir);
  auto path = utf8(dir.native());
  auto image = dib32(400, 300);
  image.bytes[44] = 56;
  const Millis time = 1750000000000;
  Event event{time, 1, "test", Origin::edited, image};
  {
    auto db = std::get<1>(open_store(path));
    CHECK(db->append(event).index());
    CHECK(db->append(event).index());
    CHECK(db->save({0, "test", "name", "text"}).index());
  }
  Library files(dir);
  auto key = files.put(image, time);
  auto file = files.original(key);
  auto bytes = load_file(file);
  CHECK(bytes.size() == image.bytes.size() + 14);
  atomic_save(file, Bytes{1, 2, 3}, true);
  CHECK(!open_store(path, &files).index());
  {
    auto db = std::get<1>(open_store(path));
    CHECK(std::get<Image>(std::get<1>(db->read(1)).payload).bytes ==
          image.bytes);
  }
  atomic_save(file, bytes, true);
  auto store = std::get<1>(open_store(path, &files));
  CHECK(fs::exists(dir / L"before-v2.db"));
  CHECK(std::get<1>(store->picture(2)) == key);
  {
    auto c = detail::connect(dir / "clipboard.db", SQLITE_OPEN_READONLY);
    CHECK(detail::scalar(
              c.get(),
              "SELECT count(*) FROM content WHERE pixels IS NOT NULL") == 0);
    CHECK(detail::scalar(c.get(), "PRAGMA user_version") == 2);
  }
  auto mini = files.thumb(*store, 1);
  CHECK(mini.width == 176);
  auto stash = file;
  stash += L".hold";
  fs::rename(file, stash);
  CHECK(files.thumb(*store, 2).bytes == mini.bytes);
  CHECK(!store->read(1).index());
  fs::rename(stash, file);
  CHECK(store->erase(1).index() && fs::exists(file));
  CHECK(store->annotate(2, "OCR 日本語").index());
  CHECK(std::get<1>(store->list(Kind::image, {"日本語"})).size() == 1);
  Query filter;
  filter.source = "test";
  CHECK(std::get<1>(store->list(Kind::image, filter)).size() == 1);
  filter.since = time + 1;
  CHECK(std::get<1>(store->list(Kind::image, filter)).empty());
  CHECK(store->pin(2, true).index());
  CHECK(store->configure({1, 1, 1, 0, 0}).index());
  CHECK(!store->append(event).index());
  CHECK(fs::exists(file));
  CHECK(std::get<1>(store->snippets({})).size() == 1);
  namespace shelf = ui::image_shelf;
  const auto shelfRoot=root / L"ImageSnippets";
  const auto fixtureName=L"画像 一.png";
  CHECK(fs::create_directory(shelfRoot));
  CHECK(shelf::readCatalog(shelfRoot)==shelf::Catalog{});
  auto shelfImage=encode(image,false);
  atomic_save(shelfRoot / fixtureName,shelfImage);
  auto encoded=shelf::encode({{utf8(fixtureName),{"表示名","分類"}}});
  CHECK(encoded);
  const Bytes indexBytes(encoded->begin(),encoded->end());
  const auto indexFile=shelfRoot / shelf::fileName;
  atomic_save(indexFile,Bytes{0xff},true);
  CHECK(!shelf::readCatalog(shelfRoot));
  CHECK(load_file(indexFile)==Bytes{0xff});
  atomic_save(indexFile,indexBytes,true);
  CHECK(shelf::readCatalog(shelfRoot)->at(utf8(fixtureName)).group=="分類");
  CHECK(shelf::readOrder(shelfRoot)==shelf::Order{});
  auto orderText=shelf::encodeOrder({{utf8(fixtureName),true}});CHECK(orderText);
  Bytes orderData(orderText->begin(),orderText->end());auto orderPath=shelfRoot/shelf::orderFile;
  atomic_save(orderPath,Bytes{0xff},true);CHECK(!shelf::readOrder(shelfRoot));
  atomic_save(orderPath,orderData,true);CHECK(shelf::readOrder(shelfRoot)->front().removed);
  // An old or locked staging file cannot invalidate the last published order.
  auto part=orderPath;part+=L".part";
  HANDLE blocker=CreateFileW(part.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
  CHECK(blocker!=INVALID_HANDLE_VALUE);bool failed=false;
  try { atomic_save(orderPath,Bytes{0},true); } catch (...) {failed=true;}
  CloseHandle(blocker);CHECK(failed && load_file(orderPath)==orderData);
  auto pref=root/L"preferences.txt";
  atomic_save(pref,Bytes{1,2}); // synthetic byte-for-byte sidecar
  backupData(dir,false);
  auto first=backupGenerations(root);
  CHECK(first.size()==1&&first[0].available&&first[0].bytes>0);
  auto oldest=first[0].name;auto oldDb=root/oldest/L"data"/L"clipboard.db";
  auto oldDbBytes=load_file(oldDb);
  atomic_save(pref,Bytes{3,4},true);
  backupData(dir,false);
  auto rows=backupGenerations(root);
  CHECK(rows.size()==2&&rows[0].time>rows[1].time&&rows[1].name==oldest);
  auto second=rows[0].name;
  bool refused=false;try{backupData(dir,true,L"../data");}catch(...){refused=true;}CHECK(refused);
  // A pending stage and an incomplete generation must never be restore sources.
  CHECK(fs::create_directory(root/L"pending-1000000000000"));
  CHECK(fs::create_directory(root/L"Backup-1000000000000"));
  auto partial=backupGenerations(root);
  CHECK(partial.size()==3&&!partial.back().available);
  // Corrupt synthetic sidecar prevents publication, preserving previous archive bytes.
  atomic_save(indexFile,Bytes{0xff},true);refused=false;
  try{backupData(dir,false);}catch(...){refused=true;}CHECK(refused);
  CHECK(backupGenerations(root).size()==3&&load_file(oldDb)==oldDbBytes);
  atomic_save(indexFile,indexBytes,true);
  // A locked sidecar cannot turn a partial copy into a published generation.
  HANDLE held=CreateFileW(pref.c_str(),GENERIC_READ,0,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
  CHECK(held!=INVALID_HANDLE_VALUE);refused=false;
  try{backupData(dir,false);}catch(...){refused=true;}CloseHandle(held);
  CHECK(refused&&backupGenerations(root).size()==3&&load_file(oldDb)==oldDbBytes);
  CHECK(fs::remove(root/L"Backup-1000000000000")); // our empty test fixture only
  const auto policy=root/L"backup-limits.txt";atomic_save(policy,Bytes{'1',' ','0','\n'});
  backupData(dir,false);CHECK(backupGenerations(root).size()==3);
  refused=false;try{backupData(dir,false);}catch(...){refused=true;}
  CHECK(refused&&backupGenerations(root).size()==3&&load_file(oldDb)==oldDbBytes);
  backupData(dir,true,oldest);
  // Prove the explicitly chosen older generation is used, not the latest.
  int restoredCount=0;for(auto& e:fs::directory_iterator(root))
    if(e.path().filename().wstring().starts_with(L"Restored-")){
      auto bytes=load_file(e.path()/L"preferences.txt");CHECK(bytes==Bytes({1,2}));++restoredCount;}
  CHECK(restoredCount==1&&load_file(pref)==Bytes({3,4}));
  backupData(dir,true); // original latest-generation entry point remains usable
  bool restored=false;
  for (auto &e : fs::directory_iterator(root))
    if (e.path().filename().wstring().starts_with(L"Restored-")) {
      restored=true;
      auto out=e.path() / L"ImageSnippets";
      CHECK(load_file(out / fixtureName)==shelfImage);
      CHECK(load_file(out / shelf::fileName)==indexBytes);
      CHECK(load_file(out / shelf::orderFile)==orderData);
      Library copy(e.path() / "data");
      auto db = std::get<1>(open_store(utf8(copy.dir.native()), &copy));
      CHECK(std::get<Image>(std::get<1>(db->read(2)).payload).bytes ==
            image.bytes);
    }
  CHECK(restored && load_file(indexFile)==indexBytes &&
        load_file(shelfRoot / fixtureName)==shelfImage);
  CHECK(store->erase(2).index() && !fs::exists(file) &&
        fs::is_empty(dir / "thumbnails"));
  CHECK(store->append(event).index() && fs::exists(file));
  CHECK(store->clear_history().index() && !fs::exists(file));
  CHECK(std::get<1>(store->snippets({})).size() == 1);
  auto prefs = root / "test.txt";
  atomic_save(root / "test.txt.part", Bytes{0});
  atomic_save(prefs, Bytes{1}, true);
  CHECK(load_file(prefs) == Bytes{1});
  const auto untouched = image.bytes;
  auto png = encode(image, false);
  auto jpg = encode(image, true);
  CHECK(jpg[0] == 255 && jpg[1] == 216 && png[0] == 137);
  auto pic = parse_image(png, Encoding::png);
  CHECK(pic && raster(*pic).width == 400);
  auto dangling = files.put(*pic, time);
  files.recover();
  CHECK(!fs::exists(files.original(dangling)) && fs::exists(dir / "recovery"));
  CHECK(transform(image, 0, L"3 4 15 19").height == 19);
  CHECK(transform(image, 1, L"200 120").width == 200);
  for (int i = 2; i <= 5; i++)
    CHECK(transform(image, i, i == 5 ? L"1 2 Test" : L"1 1 100 50").bytes !=
          image.bytes);
  CHECK(transform(image, 4, L"110 60 -100 -10").bytes != untouched);
  CHECK(transform(image, 4, L"110 60 0 -30").bytes != untouched);
  CHECK(transform(image, 4, L"110 60 -100 0").bytes != untouched);
  CHECK(encode(image, true, 1).size() > 2);
  CHECK(encode(image, true, 100).size() > 2);
  CHECK(image.bytes == untouched);
  CHECK(colorText(L"1, 2, 3").starts_with(L"#010203"));
  CHECK(colorText(L"#ff0000").ends_with(L"rgb(255, 0, 0)"));
  for (bool en : {false, true}) {
    auto canvas = dib32(600, 100);
    std::fill(canvas.bytes.begin() + 40, canvas.bytes.end(), 255);
    auto sample = transform(canvas, 5,
                            en ? L"5 8 SAMPLE TEXT 12345"
                               : L"5 8 日本語の文字認識試験 12345");
    try {
      auto text = recognize(sample, en);
      printf("OCR %s characters=%zu digits=%d\\n", en ? "en" : "ja",
             text.size(), int(text.find(L"12345") != text.npos));
    } catch (...) {
      printf("OCR %s unavailable\\n", en ? "en" : "ja");
    }
  }
  CoUninitialize();
  return 0;
}
