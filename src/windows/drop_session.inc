// Host-owned UI state. Only explicit confirmation submits Store writes.
bool dropRegistered=false,dropReading=false,dropWriting=false;
std::shared_ptr<std::atomic_bool> dropCancelled;
std::uint64_t dropSerial=0;
std::size_t dropOffset=0;
std::vector<int> dropLinks;
bool dropResult=false;
std::wstring dropReport;
bool holdDropOpen() const {return dropPage()&&!dropResult&&!dropWriting&&!stagedDrop;}
std::shared_ptr<incoming::Batch> stagedDrop;
bool dropPage() const {return p.page==6&&toolPage==16;}
bool canDrop() const {
 return dropRegistered&&dropPage()&&!paused&&!temporary&&!closing&&!dropReading&&!dropWriting&&!dropResult&&!stagedDrop&&IsWindowVisible(p.hwnd);
}
void cancelDrop(){
 if(dropCancelled)dropCancelled->store(true);
 dropCancelled.reset();++dropSerial;dropReading=false;stagedDrop.reset();dropResult=false;dropLinks.clear();dropReport.clear();
}
void openDrop(){
 if(dropWriting){p.notify(L"履歴へ保存中です");return;}
 if(!dropRegistered||closing||paused||temporary){
  p.notify(!dropRegistered?L"ドロップ受付を登録できません":L"通常履歴の監視中のみ取り込めます");return;
 }
 cancelDrop();dropOffset=0;toolPage=16;
 p.options={{L"ここにファイルをドロップ",L"画像は原形式で保存・その他はパス情報のみ"},
            {L"受付を閉じる",L"確認前は何も保存しません"}};
 p.form(6,L"ドロップ受付  /  ローカルのみ・最大32件");
}
bool stageDrop(std::vector<std::wstring> paths){
 if(!canDrop())return false;
 if(paths.empty()){p.notify(L"対象の件数またはパスが上限を超えています");return false;}
 auto serial=++dropSerial;auto sheet=p.workspace.epoch;
 auto stop=std::make_shared<std::atomic_bool>(false);
 if(!worker.background(p.hwnd,[this,serial,sheet,stop,paths=std::move(paths)]{
  std::shared_ptr<incoming::Batch> batch;
  try{batch=std::make_shared<incoming::Batch>(incoming::prepare(paths,[&]{return stop->load();}));}catch(...){}
  return [this,serial,sheet,batch]{
   if(serial!=dropSerial)return;
   dropReading=false;
   if(!canDrop()||sheet!=p.workspace.epoch)return;
   if(!batch||batch->preview.empty()){
    p.heading=L"受付できません  /  パス・形式・サイズ・アクセス権を確認";p.refresh();return;
   }
   stagedDrop=batch;dropOffset=0;reviewDrop();
  };
 })){
   p.notify(L"ほかの操作を処理中です。完了後にドロップしてください");return false;
 }
 dropCancelled=std::move(stop);dropReading=true;p.heading=L"読み取り中  /  戻ると取り消します";p.refresh();return true;
}
void reviewDrop(){
 if(!stagedDrop)return;
 const auto& b=*stagedDrop;
 auto end=std::min(dropOffset+8,b.preview.size());
 p.options={{b.entries.empty()?L"続けて取り込む":L"履歴へ保存",L"画像 "+std::to_wstring(b.images)+L"件  /  パス情報 "+std::to_wstring(b.metadata)+L"件"},
            {L"取消して次の取り込み",L"未保存の候補を破棄"}};
 // Keep confirmation/Cancel visible above the bounded local preview.
 for(auto i=dropOffset;i<end;++i)
  p.options.emplace_back(b.preview[i].name,b.preview[i].detail);
 if(b.preview.size()>8) {
  p.options.emplace_back(L"前の8件",dropOffset?L"前へ":L"先頭");
  p.options.emplace_back(L"次の8件",end<b.preview.size()?L"次へ":L"末尾");
 }
 p.form(6,L"保存前の確認 "+std::to_wstring(dropOffset+1)+L"–"+std::to_wstring(end)+L"/"+std::to_wstring(b.preview.size())+L"  除外 "+std::to_wstring(b.skipped)+L"・重複 "+std::to_wstring(b.duplicates));
}
void commitDrop(){
 auto batch=stagedDrop;
 if(!dropPage()||!batch||batch->entries.empty()||dropWriting||closing||temporary||paused||!IsWindowVisible(p.hwnd))return;
 dropReport.clear();
 auto count=batch->entries.size();auto ticket=dropSerial;
 if(!worker.submit([this,batch,count,ticket](Store& db)->Action{
   std::size_t savedCount=0,images=0;
   for(auto& item:batch->entries){
    try{Event e{now(),0,"Clipvionyx Drop",Origin::drop,std::move(item)};
        if(db.append(e).index()!=1)break;++savedCount;if(std::holds_alternative<Image>(e.payload))++images;}
    catch(...){break;}
   }
   std::wstring report;size_t position=0;
   for(const auto& item:batch->preview){const wchar_t* state=!item.candidate?L"除外":(position++<savedCount?L"保存済":L"未保存");
     report+=std::wstring(state)+L" / "+item.name+L"： "+item.detail+L"\r\n";}
   return [this,report=std::move(report),savedCount,count,ticket,images,skipped=batch->skipped,dup=batch->duplicates]{
    --pending;dropWriting=false;
    if(savedCount!=count)failed=true;
    if(closing&&!pending){if(failed)MessageBox(p.hwnd,L"一部の履歴を保存できませんでした。",L"Clipvionyx",MB_ICONWARNING);PostQuitMessage(0);return;}
    status();
    if(closing)return;
    auto result=std::wstring(!savedCount?L"保存失敗":(savedCount<count||skipped)?L"一部保存":L"保存完了")
      +L"：画像 "+std::to_wstring(images)+L"件・パス "+std::to_wstring(savedCount-images)+L"件";
    if(dropPage()&&ticket==dropSerial&&!temporary&&IsWindowVisible(p.hwnd)){
      dropReport=report;dropResult=true;p.options.clear();dropLinks.clear();
      if(images){p.options.emplace_back(L"画像履歴を開く",L"保存した画像本体を確認");dropLinks.push_back(1);}
      if(savedCount>images){p.options.emplace_back(L"ファイル履歴を開く",L"保存したパス情報を確認");dropLinks.push_back(2);}
      p.options.emplace_back(L"続けて取り込む",L"新しい投入として受付");dropLinks.push_back(-1);
      p.options.emplace_back(L"一覧へ戻る",L"既存の絞り込みをそのまま保持");dropLinks.push_back(-2);
      dropLinks.push_back(-3);dropReport+=L"\r\n"+result+L" / 未保存 "+std::to_wstring(count-savedCount);
      p.options.emplace_back(L"取り込み結果の詳細",L"除外 "+std::to_wstring(skipped)+L"・重複 "+std::to_wstring(dup)+L"・未保存 "+std::to_wstring(count-savedCount));
      p.form(6,result);
    } else if(!p.page&&!p.detail&&IsWindowVisible(p.hwnd))reload();
    p.notify(result);
   };
 },true)){p.notify(L"保存処理が混雑しています。確認内容は保持しました");return;}
 ++pending;dropWriting=true;stagedDrop.reset();dropCancelled.reset();
 p.options.clear();p.form(6,L"履歴へ保存中");status();
}
