// Host-owned UI state. Only explicit confirmation submits Store writes.
bool dropRegistered=false,dropReading=false,dropWriting=false;
std::shared_ptr<std::atomic_bool> dropCancelled;
std::uint64_t dropSerial=0;
std::size_t dropOffset=0;
std::shared_ptr<incoming::Batch> stagedDrop;
bool dropPage() const {return p.page==6&&toolPage==16;}
bool canDrop() const {
 return dropRegistered&&dropPage()&&!paused&&!temporary&&!closing&&!dropReading&&!dropWriting&&!stagedDrop&&IsWindowVisible(p.hwnd);
}
void cancelDrop(){
 if(dropCancelled)dropCancelled->store(true);
 dropCancelled.reset();++dropSerial;dropReading=false;stagedDrop.reset();
}
void openDrop(){
 if(dropWriting){p.notify(L"履歴へ保存中です");return;}
 if(!dropRegistered||closing||paused||temporary){
  p.notify(!dropRegistered?L"ドロップ受付を登録できません":L"通常履歴の監視中のみ取り込めます");return;
 }
 cancelDrop();dropOffset=0;toolPage=16;
 p.options={{L"ここにファイルをドロップ",L"PNG・JPEG は画像、ほかはパス情報のみ"},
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
   if(!batch||batch->entries.empty()){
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
 auto end=std::min(dropOffset+8,b.names.size());
 p.options={{L"履歴に追加（全対象）",L"画像 "+std::to_wstring(b.images)+L"件  /  パス情報 "+std::to_wstring(b.metadata)+L"件"},
            {L"キャンセル",L"未保存の候補を破棄"}};
 // Keep confirmation/Cancel visible above the bounded local preview.
 for(auto i=dropOffset;i<end;++i)
  p.options.emplace_back(b.names[i],std::holds_alternative<Image>(b.entries[i])?L"画像履歴として保存":L"パス情報のみ・本体保存なし");
 p.options.emplace_back(L"対象名：前の8件",dropOffset?L"前へ":L"先頭");
 p.options.emplace_back(L"対象名：次の8件",end<b.names.size()?L"次へ":L"末尾");
 p.form(6,L"保存前の確認 "+std::to_wstring(dropOffset+1)+L"–"+std::to_wstring(end)+L"/"+std::to_wstring(b.names.size())+L"  除外 "+std::to_wstring(b.skipped)+L"・重複 "+std::to_wstring(b.duplicates));
}
void commitDrop(){
 auto batch=stagedDrop;
 if(!dropPage()||!batch||closing||temporary||paused||!IsWindowVisible(p.hwnd))return;
 auto count=batch->entries.size();
 if(!worker.submit([this,batch,count](Store& db)->Action{
   std::size_t savedCount=0;
   for(auto& item:batch->entries){
    try{Event e{now(),0,"Clipvionyx Drop",Origin::drop,std::move(item)};
        if(db.append(e).index()!=1)break;++savedCount;}
    catch(...){break;}
   }
   return [this,savedCount,count]{
    --pending;dropWriting=false;
    if(savedCount!=count)failed=true;
    if(closing&&!pending){if(failed)MessageBox(p.hwnd,L"一部の履歴を保存できませんでした。",L"Clipvionyx",MB_ICONWARNING);PostQuitMessage(0);return;}
    status();
    if(!closing){p.notify(L"履歴へ保存 "+std::to_wstring(savedCount)+L"/"+std::to_wstring(count)+L"件");
      if(!p.page&&!p.detail&&IsWindowVisible(p.hwnd))reload();}
   };
 },true)){p.notify(L"保存処理が混雑しています。確認内容は保持しました");return;}
 ++pending;dropWriting=true;cancelDrop();returnList();status();
}
