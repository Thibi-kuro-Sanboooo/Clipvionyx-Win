// Host operations. All Store mutations run on worker.
std::array<Id, 4> saved{};
std::array<Id, 4> before{};
std::array<std::vector<Id>, 4> pages;
policy::PasteQueue queue;
struct Delivery {
  policy::PasteQueue::Request request;
  Destination destination;
  std::uint64_t revision;
  DWORD clipboard;
  ULONGLONG deadline;
};
std::optional<Delivery> delivery;
void cancelPaste() {
  KillTimer(p.hwnd, 2);
  delivery.reset();
}
void sendReserved() {
  if (!delivery)
    return;
  const auto &item = *delivery;
  if (closing || !hasTray || !queue.valid(item.request) ||
      GetForegroundWindow() != p.hwnd || !item.destination.window ||
      p.rangeGesture || p.batch.active() || item.revision != p.revision || !item.clipboard ||
      GetClipboardSequenceNumber() != item.clipboard ||
      GetTickCount64() >= item.deadline) {
    cancelPaste();
    p.notify(L"送信を中止しました。キューは保持しています");
    return;
  }
  for (int key : {VK_CONTROL, VK_SHIFT, VK_RETURN, VK_MENU, VK_LWIN, VK_RWIN, 'V' + 0}) {
    if (GetAsyncKeyState(key) & 0x8000) {
      if (!SetTimer(p.hwnd, 2, 24, nullptr)) {
        cancelPaste();
        issue();
      }
      return;
    }
  }
  auto itemCopy = std::move(*delivery);
  cancelPaste();
  DWORD sequence{};
  if (!publish(p.hwnd, utf8(itemCopy.request.value), &sequence, itemCopy.clipboard)) {
    issue();
    return;
  }
  hide();
  const bool sent = itemCopy.destination.paste(sequence);
  queue.settle(itemCopy.request, sent);
  if (!sent) {
    if (!p.page)
      p.reload();
    p.show();
    p.notify(L"送信を確認できません。貼付先を確認してください（キュー保持）");
  } else if (p.page == 6 && toolPage == 1) {
    menu(1);
  }
}
std::deque<std::pair<Id, std::shared_ptr<Event>>> memory;
std::shared_ptr<std::atomic_bool> ramSearch;
void cancelRamSearch() {if(ramSearch) ramSearch->store(true);ramSearch.reset();}
Id nextLocal = -1, editing = 0, activePicture = 0;
bool autoOcr = false;
bool temporary = false, pinnedOnly = false, english = false, fifo = true,
     selecting = false;
ui::Binding summon;
std::optional<std::string> snippetGroup;std::optional<Snippet> pendingSnippetDelete,menuSnippet;
int order = 0, editOption = 0, toolPage = 0;
Limits limits;
std::shared_ptr<Image> working;
bool edited = false;
ui::Undo<Image> undo;
ui::Pt textOrigin;
int quality = 78;
void clearEdit() {
  working.reset();
  undo.clear();
  p.canvasPreview.reset();
  p.drag.reset();
  p.selection.reset();
  activePicture = 0;
  edited = false;
}
bool validImage() const {
  return p.tab == 1 && p.detail && working &&
         policy::validPreview(p.selected(), activePicture);
}
void openCanvas(std::shared_ptr<Image> next = {}, int op = -1, std::wstring argument = {}) {
  if (!validImage()) return;
  // Decode/transform on demand; moving the pointer redraws only the small DIB.
  // A single background slot is shared with OCR and backups, not Store writes.
  const auto original = working;
  const auto ticket = p.workspace.epoch;
  const auto sourceId = activePicture;
  const auto tool = p.brush;
  const auto token = generation;
  if (!worker.background(p.hwnd, [this, original, next, op, argument = std::move(argument),
                                    ticket, sourceId, tool, token] {
        std::shared_ptr<Image> changed, preview;
        try {
          changed = next ? next : op < 0 ? original :
                     std::make_shared<Image>(transform(*original, op, argument));
          preview = std::make_shared<Image>(raster(*changed, 960));
        } catch (...) {
        }
        return [this, changed, preview, original, next, op, ticket, sourceId, tool, token] {
          if (closing || !IsWindowVisible(p.hwnd) || token != generation ||
              ticket != p.workspace.epoch || p.brush != tool ||
              sourceId != activePicture || original != working || !validImage())
            return;
          if (!preview) {
            p.notify(L"加工できません。入力・画像サイズ・メモリを確認してください");
            return;
          }
          if (next)
            undo.pop();
          else if (op >= 0)
            undo.keep(working);
          working = changed;
          edited = bool(undo.original);
          p.rows[p.index].image = working;
          p.pixelsX = int(working->width);
          p.pixelsY = int(working->height);
          p.canvasPreview = preview;
          p.selection.reset();
          p.form(ui::Workspace::canvas, L"画像編集   /   " + std::to_wstring(p.pixelsX) +
                 L" × " + std::to_wstring(p.pixelsY) + (edited ? L"   未保存" : L"   原画像") +
                 (working->original && (working->original->frames>1 || working->original->ext=="apng") ? L"　先頭面表示・編集は静止画" : L""));
        };
      })) {
    p.notify(L"他の処理の完了後にもう一度操作してください");
    return;
  }
  p.notify(L"プレビューを準備中…");
}
void canvasAction(int id) {
  if (!validImage()) return;
  if (id >= 120 && id <= 125 && id != 121) {
    p.workspace.leave();
    p.brush = id-120;
    p.drag.reset();
    p.selection.reset();
    p.invalidateTargets();
    p.refresh();
    return;
  }
  if (id == 130) {
    if (!undo.original) p.notify(L"原画像です");
    else openCanvas(undo.frames.empty() ? undo.original : undo.frames.back());
    return;
  }
  if (id == 131) {
    p.form(ui::Workspace::resize, L"サイズ変更", L"", std::to_wstring(working->width),
           std::to_wstring(working->height));
    return;
  }
  if (id == 132) {
    if (publish(p.hwnd,*working)) p.notify(working->original ? L"原形式をコピーしました（貼付先によっては原本ファイルコピーを使用）" : L"静止画像をコピーしました");
    else issue();
    return;
  }
  if (id == 133 || id == 135) {
    menu(2);
    if (id == 133) {
      toolPage = 12;
      p.options = {p.options[6],p.options[7],p.options[8],p.options[9],p.options[12]};
      p.heading = L"別保存  /  原画像は変更しません";
      p.invalidateTargets();
      p.refresh();
    }
    return;
  }
  if (id == 134) {
    p.form(0,L"");
    p.detail = true;
    return;
  }
  if (id == 136 || id == 137) {
    if (temporary) { p.notify(L"一時履歴では保存できません"); return; }
    if (id == 137) {
      p.form(ui::Workspace::jpeg,L"JPEG 出力",L"",std::to_wstring(quality));
      return;
    }
    exportImage(6);
    return;
  }
  if (id != 138 || !p.selection) return;
  const auto d = *p.selection;
  const auto a = d.area();
  std::wostringstream args;
  if (p.brush == 5) {
    textOrigin = d.start;
    editOption = 6;
    p.form(7,L"挿入する文字  /  1 行");
    return;
  }
  if ((p.brush == 4 && a.w == 1 && a.h == 1) ||
      (p.brush != 4 && (a.w < 2 || a.h < 2))) {
    p.notify(L"画像上でドラッグしてください");
    return;
  }
  if (p.brush == 4)
    args << d.start.x << L" " << d.start.y << L" " << d.end.x-d.start.x << L" " << d.end.y-d.start.y;
  else
    args << a.x << L" " << a.y << L" " << a.w << L" " << a.h;
  openCanvas({},p.brush,args.str());
}
void exportImage(int i) {
  if (temporary || !validImage() || !(i==6||i==7||i==8||i==12||i==13||i==15)) return;
  const bool raw=i==12||i==13;
  if(raw&&(!working->original||edited)){p.notify(L"取り込み時の未編集原本を選んでください");return;}
  auto sequence=GetClipboardSequenceNumber();
  auto path = root() / (i == 8 ? L"ImageSnippets" : L"Exports");
  fs::create_directory(path);
  detail::require(!(GetFileAttributes(path.c_str()) & FILE_ATTRIBUTE_REPARSE_POINT));
  auto file = path / (std::to_wstring(now()) + (raw ? L"."+wide(working->original->ext) : i==15 ? L".bmp" : i==7 ? L".jpg" : L".png"));
  const auto ticket = p.workspace.epoch;
  if (!worker.background(p.hwnd, [this, path, file, i, raw, sequence, im=working, ticket, q=quality] {
        bool ok = false;
        try {
          auto data = raw ? im->original->bytes : i==15 ? bmp24(raster(*im)) : encode(*im,i==7,q);
          detail::require(!(GetFileAttributes(path.c_str()) & FILE_ATTRIBUTE_REPARSE_POINT));
          if(i==8){std::unique_lock hold(library->snapshot);atomic_save(file,data);}
          else atomic_save(file,data);
          ok = true;
        } catch (...) {}
        return [this, path, file, i, ok, ticket, sequence] {
          if (!ok) { issue(); return; }
          if (closing || !IsWindowVisible(p.hwnd) || ticket != p.workspace.epoch) return;
          if(i==13){if(GetForegroundWindow()==p.hwnd&&publish_exported_file(p.hwnd,file.wstring(),sequence))p.notify(L"原本ファイルをコピーしました");else p.notify(L"ファイルは保存済み。クリップボードは更新できませんでした");}
          else if (i == 8) {
            try { images(); } catch (...) { issue(); return; }
            p.notify(L"画像を登録しました");
          } else {
            p.notify(L"別ファイルとして保存しました");
            showFolder(path);
          }
        };
      }))
    p.notify(L"別の処理が進行中です");
  else
    p.notify(L"別ファイルに保存中…");
}
std::string sourceFilter;
bool strictSearch = false;
Millis dayStart=0,dayEnd=0;
calendar::Month selectedMonth;
int selectedDay=0;
void clearDate() {dayStart=dayEnd=0;selectedDay=0;p.dateFilterLabel.clear();}
void openCalendar() {
  if(selectedDay)p.visibleMonth=selectedMonth;
  else {SYSTEMTIME local{};GetLocalTime(&local);p.visibleMonth={local.wYear,local.wMonth};}
  showMonth();
}
void showMonth() {
  const auto month=p.visibleMonth; const int tab=p.tab;
  p.calendarCounts.reset();
  auto title=std::to_wstring(month.year)+L" 年 "+std::to_wstring(month.month)+L" 月";
  p.form(ui::Workspace::calendar,title+L" / 件数を確認中");
  const auto epoch=p.workspace.epoch;
  auto apply=[this,epoch,title](Result<calendar::Counts> counts){
    if(closing||p.page!=ui::Workspace::calendar||p.workspace.epoch!=epoch)return;
    if(auto c=std::get_if<calendar::Counts>(&counts)){
      p.calendarCounts=*c;p.heading=title+L" / 色付き＝履歴あり";
    } else p.heading=title+L" / 件数取得不可";
    p.refresh();
  };
  if(temporary){ // no database lookup or persisted temporary metadata
    calendar::Counts c{};calendar::MonthRange r(month);
    for(const auto& [id,e]:memory)if(int(e->payload.index())==tab)r.add(c,e->utc_ms);
    apply(c);return;
  }
  if(!worker.list([apply,month,tab](Store& db)->Action {
    auto value=db.counts(Kind(tab),month);
    return [apply,value]{apply(value);};
  }))apply(Failure{Error::busy});
}
int period = 0;
unsigned minChars = 0;
std::wstring sourceTemplate;
using ShelfLabels = ui::image_shelf::Labels;
struct ShelfRow {
  fs::path file;
  ShelfLabels labels;
  std::optional<ui::image_shelf::Identity> stamp;
};
std::vector<ShelfRow> shelf;
std::optional<ShelfRow> shelfEditTarget;
std::string shelfQuery;
bool shelfManaging=false, shelfIndexHealthy=true;
bool shelfRemoved=false;
ui::image_shelf::Order shelfSavedOrder,shelfDiskOrder;
std::optional<ShelfRow> shelfBefore,shelfAfter;
size_t shelfStart{};
static constexpr size_t shelfPage=7;
void images(size_t offset = 0) {
  namespace catalog=ui::image_shelf;
  const auto dir=root() / L"ImageSnippets";
  if (!fs::exists(dir) && !temporary) fs::create_directory(dir);
  std::optional<catalog::Catalog> tags;
  std::vector<ShelfRow> fresh;
  std::map<std::string,ShelfRow,std::less<>> foundRows;
  std::vector<std::string> disk;
  std::optional<catalog::Order> ordering;
  if (fs::exists(dir)) {
    detail::require(catalog::safeDirectory(dir),Error::denied);
    try { tags=catalog::readCatalog(dir);ordering=catalog::readOrder(dir); } catch (...) {} // Keep legacy copies usable.
    search::Pattern query(shelfQuery);
    for (auto &entry : fs::directory_iterator(dir)) {
      const auto file=entry.path();
      if (file.extension()!=L".png" || !catalog::regular(GetFileAttributesW(file.c_str())))
        continue;
      const auto key=utf8(file.filename().wstring());
      if(!catalog::key(key))continue;
      disk.push_back(key);
      const auto found=tags ? tags->find(key) : catalog::Catalog::const_iterator{};
      const auto meta=tags && found!=tags->end() ? found->second : ShelfLabels{};
      if (shelfQuery.empty() || query.find(key) || query.find(meta.name) || query.find(meta.group))
        foundRows.emplace(key,ShelfRow{file,meta});
    }
  } else {tags.emplace();ordering.emplace();}
  shelfSavedOrder=ordering.value_or(catalog::Order{});
  shelfDiskOrder=catalog::reconcileOrder(shelfSavedOrder,disk);
  shelfIndexHealthy=bool(tags)&&bool(ordering);
  if(temporary || !shelfIndexHealthy){shelfManaging=false;shelfRemoved=false;}
  for(auto& e:shelfDiskOrder)if(e.removed==shelfRemoved)
    if(auto it=foundRows.find(e.id);it!=foundRows.end())fresh.push_back(std::move(it->second));
  shelf=std::move(fresh);

  if (temporary || !shelfIndexHealthy) shelfManaging=false;
  // Preserve previous descending-filename order and one-click copying. The
  // visibly separate organizer never publishes to the clipboard.

  toolPage=7;
  p.options={{L"フォルダーを開く", L"既存の PNG ファイル"},
             {L"絞り込み…", shelfQuery.empty() ? L"名前・分類・ファイル名" : wide(shelfQuery)},
             {shelfManaging ? L"コピーに戻る" : L"画像定型を整理",
               !shelfIndexHealthy ? L"管理情報を読み込めません" : temporary ? L"一時履歴では保存できません" :
               shelfManaging ? L"項目を押すと画像をコピー" : L"項目を押してもコピーしません"},
             {L"一覧に戻る", L"履歴と画像編集へ"},
             {shelfRemoved ? L"使用中の棚へ" : L"棚から外した画像",L"原画像を消さずに戻せます"}};
  shelfStart=std::min(offset,shelf.empty() ? size_t{} : (shelf.size()-1)/shelfPage*shelfPage);
  const auto end=std::min(shelfStart+shelfPage,shelf.size());
  for (size_t i=shelfStart;i<end;++i) {
    const auto &row=shelf[i];
    p.options.emplace_back(row.labels.name.empty() ? row.file.stem().wstring() : wide(row.labels.name),
        shelfManaging ? L"原本: "+row.file.filename().wstring() :
            L"画像をコピー  /  "+(row.labels.group.empty() ? std::wstring(L"分類なし") : wide(row.labels.group)));
  }
  if (shelfStart || end<shelf.size()) {
    p.options.emplace_back(L"前へ",shelfStart ? L"前のページ" : L"先頭です");
    p.options.emplace_back(L"次へ",end<shelf.size() ? L"次のページ" : L"最後です");
  }
  p.form(6,(shelfRemoved ? std::wstring(L"棚から外した画像  /  ") : shelfManaging ? std::wstring(L"画像定型を整理  /  ") : L"画像定型  /  ")+
            std::to_wstring(shelf.empty() ? 0 : shelfStart+1)+L"–"+std::to_wstring(end)+
            L" / "+std::to_wstring(shelf.size())+L" 件");
  if (!shelfIndexHealthy) p.notify(L"管理情報は変更しません。フォルダーで画像を確認できます");
}
void shelfOptions() {
  if(!shelfEditTarget || !shelfManaging || temporary)return;
  toolPage=14;auto &r=*shelfEditTarget;
  p.options={{L"棚に戻る",r.file.filename().wstring()}};
  if(shelfRemoved)p.options.emplace_back(L"棚に復帰",L"保存した並び位置に復帰します");
  else {
    p.options.emplace_back(L"表示名・分類",L"ファイル名と画像を変更しません");
    p.options.emplace_back(L"一つ前へ",shelfBefore?shelfBefore->file.filename().wstring():L"先頭です");
    p.options.emplace_back(L"一つ後へ",shelfAfter?shelfAfter->file.filename().wstring():L"末尾です");
    p.options.emplace_back(L"棚から外す…",L"画像は消しません。あとで棚に戻せます");
  }
  p.form(6,L"整理  /  "+(r.labels.name.empty()?r.file.filename().wstring():wide(r.labels.name)));
}
void shelfMutation(int op) {
  namespace cat=ui::image_shelf;
  if(!shelfManaging || !shelfEditTarget || temporary || !shelfIndexHealthy)return;
  const bool remove=op==4,restore=op==5;
  auto neighbor=op==2?shelfBefore:op==3?shelfAfter:std::nullopt;
  if(!remove && !restore && !neighbor){p.notify(L"これ以上移動できません");return;}
  auto row=*shelfEditTarget;auto dir=root()/L"ImageSnippets";
  auto intent=cat::Reply{p.workspace.epoch,generation};
  if(!worker.background(p.hwnd,[this,row,neighbor,dir,intent,remove,restore,expected=shelfSavedOrder,visible=shelfDiskOrder]{
    bool ok=false;
    try {
      std::unique_lock lock(library->snapshot);
      auto labels=cat::readCatalog(dir);auto saved=cat::readOrder(dir);
      detail::require(labels && saved && *saved==expected,Error::denied);
      auto valid=[&](const ShelfRow& r){
        auto k=utf8(r.file.filename().wstring());auto it=labels->find(k);
        return r.stamp && cat::identity(r.file)==r.stamp && r.file.parent_path()==dir && cat::key(k) && cat::regular(GetFileAttributesW(r.file.c_str())) &&
          (it==labels->end()?ShelfLabels{}:it->second)==r.labels;
      };
      detail::require(valid(row)&&(!neighbor || valid(*neighbor)),Error::denied);
      std::vector<std::string> ids;
      for(const auto& entry:fs::directory_iterator(dir)){
        auto file=entry.path();auto id=utf8(file.filename().wstring());
        if(cat::key(id)&&cat::regular(GetFileAttributesW(file.c_str())))ids.push_back(std::move(id));
      }
      auto current=cat::reconcileOrder(*saved,ids);
      detail::require(current==visible && cat::changeOrder(current,utf8(row.file.filename().wstring()),
          neighbor?utf8(neighbor->file.filename().wstring()):std::string{},remove,restore),Error::denied);
      auto bytes=cat::encodeOrder(current);
      detail::require(bytes && cat::safeDirectory(dir),Error::denied);
      atomic_save(dir/cat::orderFile,Bytes(bytes->begin(),bytes->end()),true);
      ok=true;
    } catch (...) {}
    return [this,intent,ok]{
      if(!intent.current(p.workspace.epoch,generation,IsWindowVisible(p.hwnd)!=FALSE,closing,
                         p.page==6 && (toolPage==14||toolPage==15)))return;
      shelfEditTarget.reset();images(shelfStart);
      p.notify(ok?L"棚を更新しました。画像ファイルは変更していません":L"変更を保存できません。対象を選び直してください");
    };
  }))p.notify(L"ほかの処理が終わってから再試行してください");
}
void shelfEditCommand(int id) {
  namespace catalog=ui::image_shelf;
  if (id==90) { shelfEditTarget.reset(); images(shelfStart); return; }
  if (id!=91 || !shelfEditTarget || temporary || !shelfManaging || !shelfIndexHealthy)
    return;
  const auto names=ShelfLabels{utf8(p.field(0)),utf8(p.field(1))};
  if (!catalog::labels(names)) {
    p.notify(L"表示名・分類は各240バイト以内、タブと改行なしで入力してください");
    return;
  }
  const auto chosen=*shelfEditTarget;
  const catalog::Reply ticket{p.workspace.epoch,generation};
  const auto dir=root() / L"ImageSnippets";
  if (!worker.background(p.hwnd,[this,names,chosen,ticket,dir,expected=shelfSavedOrder] {
        auto done=false;
        try {
          std::unique_lock hold(library->snapshot);
          detail::require(catalog::safeDirectory(dir) &&
              chosen.stamp && catalog::identity(chosen.file)==chosen.stamp &&
              chosen.file.parent_path()==dir &&
              catalog::regular(GetFileAttributesW(chosen.file.c_str())),Error::missing);
          detail::require(catalog::readOrder(dir)==std::optional<catalog::Order>{expected},Error::denied);
          auto index=catalog::readCatalog(dir);
          detail::require(index && catalog::update(*index,utf8(chosen.file.filename().wstring()),
              chosen.labels,names),Error::denied);
          auto checked=catalog::encode(*index);
          detail::require(checked.has_value() && catalog::safeDirectory(dir),Error::denied);
          atomic_save(dir / catalog::fileName,Bytes(checked->begin(),checked->end()),true);
          done=true;
        } catch (...) {}
        return [this,done,ticket]{
          if (!ticket.current(p.workspace.epoch,generation,IsWindowVisible(p.hwnd)!=FALSE,
                              closing,p.page==ui::Workspace::shelfEdit)) return;
          if (!done) {p.notify(L"保存できません。元画像と以前の設定は保持しました"); return;}
          shelfEditTarget.reset();
          try {images(shelfStart);} catch (...) {returnList();}
          p.notify(L"表示名と分類を保存しました");
        };
      }))
    p.notify(L"ほかの処理が終わってから再試行してください");
  else
    p.notify(L"表示名と分類を保存中…");
}
void shelfCopy(const fs::path &file) {
  namespace catalog=ui::image_shelf;
  const catalog::Reply ticket{p.workspace.epoch,generation};
  const auto seq=GetClipboardSequenceNumber();
  if (!seq) {p.notify(L"クリップボードの状態を確認できません");return;}
  if (!worker.background(p.hwnd,[this,file,ticket,seq] {
        std::shared_ptr<Image> pic;
        try {
          detail::require(catalog::safeDirectory(file.parent_path()) &&
              catalog::regular(GetFileAttributesW(file.c_str())),Error::denied);
          auto data=load_file(file);
          if(auto png=parse_image(data,Encoding::png)) pic=std::make_shared<Image>(raster(*png));
        } catch (...) {}
        return [this,pic,ticket,seq]{
          if (!ticket.current(p.workspace.epoch,generation,IsWindowVisible(p.hwnd)!=FALSE,
                              closing,p.page==6 && toolPage==7 && !shelfManaging)) return;
          if (GetClipboardSequenceNumber()!=seq) {
            p.notify(L"クリップボードが更新されたためコピーを中止しました");
          } else if (!pic || !publish(p.hwnd,*pic,nullptr,seq)) {
            p.notify(L"画像をコピーできません。PNG ファイルを確認してください");
          } else p.notify(L"画像をコピーしました");
        };
      }))
    p.notify(L"ほかの処理が終わってから再試行してください");
}
fs::path root() { return library->dir.parent_path(); }
void savePrefs() {
  std::ostringstream out;
  out << p.dark << " " << p.fontSize << " " << p.step << " " << p.notices << " "
      << p.autoHide << " " << english << " " << order << " " << summon.value.legacy() << " "
      << fifo << " " << p.copyKeys << " " << ui::Extensions{summon.value, autoOcr}.save();
  auto value = out.str();
  atomic_save(root() / "preferences.txt", Bytes(value.begin(), value.end()),
              true);
}
void prefs() {
  auto path = root() / "preferences.txt";
  if (!fs::exists(path))
    return;
  auto data = load_file(path);
  std::istringstream in(std::string(data.begin(), data.end()));
  int keyChoice = 0;
  in >> p.dark >> p.fontSize >> p.step >> p.notices >> p.autoHide >> english >>
      order >> keyChoice >> fifo;
  detail::require(bool(in) && p.fontSize >= 13 && p.fontSize <= 18 &&
                  p.step >= 32 && p.step <= 44 && order >= 0 && order < 4 &&
                  keyChoice >= 0 && keyChoice < 3);
  in >> std::ws;
  if (!in.eof())
    detail::require(bool(in >> p.copyKeys));
  // Old settings and malformed optional fields cannot opt into indexing.
  auto extension = ui::Extensions::load(in,keyChoice);
  summon.value=extension.call;
  autoOcr=extension.autoIndex;
}
bool bind(int id, ui::Shortcut key) {
  return RegisterHotKey(p.hwnd,id,key.mods|MOD_NOREPEAT,key.key)!=FALSE;
}
void chooseShortcut(int id) {
  if (id==90) { menu(0); return; }
  if (id==92) {
    SetWindowText(p.fields[0],L"Ctrl+Alt+V");
    SetFocus(p.fields[0]);
    return;
  }
  if (id!=91) return;
  auto key = ui::Shortcut::parse(utf8(p.field(0)));
  if (!key) p.heading=L"入力例：Ctrl+Alt+V";
  else if (!hasTray) p.heading=L"トレイ登録後に変更できます";
  else {
    auto result=summon.change(*key,
        [this](int slot,ui::Shortcut k){return bind(slot,k);},
        [this]{savePrefs();},
        [this](int slot){return UnregisterHotKey(p.hwnd,slot)!=FALSE;});
    if (result==ui::Switch::ready) { menu(0); return; }
    if (result==ui::Switch::busy) p.heading=L"登録できません：別の組合せを指定";
    if (result==ui::Switch::saveFailure) p.heading=L"保存失敗：変更していません";
    if (result==ui::Switch::savedReleaseFailed) p.heading=L"保存済：旧キー解除には再起動";
    if (result==ui::Switch::rollbackReleaseFailed) p.heading=L"保存失敗：仮キー解除には再起動";
    if (result==ui::Switch::blocked) p.heading=L"キー解除失敗：再起動してください";
  }
  p.refresh();
  SetFocus(p.fields[0]);
}
void returnList() {
  clearEdit();
  p.detail = false;
  p.form(0, L"");
  reload();
}
std::vector<BackupGeneration> backupRows;
std::size_t backupPage=0;
generations::Policy backupPolicy;
static std::wstring backupTime(std::int64_t ms){
  ULARGE_INTEGER ticks{};ticks.QuadPart=(ms+11644473600000LL)*10000ULL;
  FILETIME utc{ticks.LowPart,ticks.HighPart},local{};SYSTEMTIME dt{};
  if(!FileTimeToLocalFileTime(&utc,&local)||!FileTimeToSystemTime(&local,&dt))return std::to_wstring(ms);
  wchar_t label[48]{};swprintf_s(label,L"%04u-%02u-%02u %02u:%02u:%02u.%03u",
    unsigned(dt.wYear),unsigned(dt.wMonth),unsigned(dt.wDay),unsigned(dt.wHour),unsigned(dt.wMinute),unsigned(dt.wSecond),unsigned(dt.wMilliseconds));return label;
}
void generationMenu(){
  toolPage=21;p.options.clear();auto start=backupPage*8;
  auto limits=backupPolicy.limits();
  p.options={{L"データ管理へ",L"世代は削除しません"},{L"一覧を再取得",L"この画面を開いた時だけ確認"},
    {L"最大世代数："+(limits.count?std::to_wstring(limits.count):std::wstring(L"無制限")),L"押して変更：無制限 / 3 / 5 / 10 / 20"},
    {L"最大容量："+(limits.bytes?std::to_wstring(limits.bytes/(1024*1024))+L" MiB":std::wstring(L"無制限")),L"超過時は新規作成を停止・旧世代は保持"},
    {L"前の8件",L"より新しい世代"},{L"次の8件",L"より古い世代"}};
  for(auto i=start;i<backupRows.size()&&i<start+8;++i){
    const auto& row=backupRows[i];auto kib=row.bytes/1024+(row.bytes%1024!=0);
    p.options.push_back({backupTime(row.time),row.available ? std::to_wstring(kib)+L" KiB・選択して復元" : L"利用不可：欠落・リンク・読取不能"});
  }
  p.form(6,L"世代一覧  "+std::to_wstring(backupRows.size())+L"件");
}
void loadGenerations(){
  toolPage=21;p.options={{L"データ管理へ",L"変更なし"}};p.form(6,L"バックアップ世代を確認中");
  auto epoch=p.workspace.epoch;auto base=root();
  if(!worker.background(p.hwnd,[this,base,epoch]()->Action{
    try {auto rows=backupGenerations(base);auto policy=loadBackupPolicy(base);
      return [this,rows=std::move(rows),policy,epoch]()mutable{
        if(closing||toolPage!=21||p.workspace.epoch!=epoch)return;
        backupRows=std::move(rows);backupPage=0;backupPolicy=policy;generationMenu();};
    }catch(...){return [this,epoch]{if(p.workspace.epoch==epoch){menu(3);p.notify(L"世代一覧または上限設定を読み取れません");}};}
  })){menu(3);p.notify(L"ほかの処理が終わってから再試行してください");}
}
void snapshotTask(bool restore,std::wstring selected={}){
  p.notify(L"データを検証中…");
  if(!worker.background(p.hwnd,[this,restore,selected=std::move(selected)]()->Action{
    std::wstring message;
    try{std::unique_lock hold(library->snapshot);backupData(library->dir,restore,selected);
        message=restore?L"別フォルダーへの復元が完了しました":L"新しい世代を作成しました";}
    catch(const Failure& f){message=f.code==Error::full?L"容量または世代数の上限：既存世代は保持しました":
      f.code==Error::corrupt?L"整合性を確認できません。既存データは保持しました":L"複製できません。保存先と選択世代を確認";}
    catch(...){message=L"複製に失敗しました。既存データは保持しました";}
    return [this,message]{if(!closing)p.notify(message);};})){issue();}
}
void menu(int kind) {
  toolPage = kind;
  if (kind == 0) {
    p.options = {
        {L"テーマ", p.dark ? L"ダーク" : L"ライト"},
        {L"文字サイズ", std::to_wstring(p.fontSize) + L" DIP"},
        {L"表示密度", std::to_wstring(p.step) + L" DIP / 行"},
        {L"外側クリックで格納", p.autoHide ? L"オン" : L"オフ"},
        {L"呼び出しキー", (summon.active ? L"" : L"未登録 / ") + wide(summon.value.name())},
        {L"操作通知", p.notices ? L"3 秒" : L"オフ"},
        {L"保存上限と期間", L"件数・画像容量・日数"},
        {L"監視除外アプリ", std::to_wstring(excluded.size()) + L" 件"},
        {L"プライバシー",
         temporary ? L"一時履歴を破棄して戻る" : L"一時履歴に切替（RAM）"},
        {L"OCR と画像検索",
         std::wstring(english ? L"英語" : L"日本語") +
             (autoOcr ? L"  /  自動オン" : L"  /  自動オフ")},
        {L"起動時の設定", L"スタートアップの管理"},
        {L"画像フォルダー", L"日付別  /  PNG・BMP"},
        {L"データ管理", L"バックアップ・復元・キャッシュ"},
        {L"バージョン情報", L"0.14.0 Preview   /   平文保存"}};
  } else if (kind == 1) {
    p.options = {
        {L"範囲 OCR", L"ドラッグで範囲指定"},
        {L"カラーピッカー", L"画面上の色をクリック"},
        {L"カラー変換", L"HEX ⇄ RGB"},
        {L"テキスト加工", L"空白・改行・大文字・小文字"},
        {L"連続貼付の順序", fifo ? L"FIFO  古い順" : L"LIFO  新しい順"},
        {L"順送りに登録…", L"テキスト履歴を複数選択"},
        {L"次を貼付", std::to_wstring(queue.size()) + L" 件待機"},
        {L"キュー解除", L"待機中の本文を破棄"},
        {L"次の36件", L"過去の履歴"},
        {L"前の36件", L"新しい履歴"},
        {L"英語の範囲 OCR", L"端末内の簡易訳・対応表現のみ"},
        {L"監視の一時停止・再開", paused ? L"停止中" : L"監視中"},
        {L"設定", L"表示・保存・プライバシー"},
        {L"アプリを終了", L"保存後に閉じる"}};
  } else if (kind == 2) {
    p.options = {{L"切り抜き", L"左 上 幅 高さ"},
                 {L"リサイズ", L"幅 高さ"},
                 {L"モザイク", L"左 上 幅 高さ"},
                 {L"枠線", L"左 上 幅 高さ"},
                 {L"矢印", L"始点X 始点Y 差X 差Y"},
                 {L"文字", L"左 上 テキスト"},
                 {L"PNG 出力", L"可逆圧縮"},
                 {L"JPEG 出力", L"品質指定・透過なし"},
                 {L"画像を定型登録", L"履歴とは独立した複製"},
                 {L"編集した画像を保存", L"別の画像履歴として追加"},
                 {L"画像プレビュー", L"編集結果を確認"},
                 {L"編集画面へ戻る", L"ドラッグ操作・元に戻す"}, {L"原形式・別出力…",L"原本保存・ファイルコピー・明示的な静止画"}};
    if(working && working->original && (working->original->frames>1 || working->original->ext=="apng")){
      p.options[6].first=L"先頭面をPNG出力";p.options[7].first=L"先頭面をJPEG出力";
      p.options[8].first=L"先頭面を静止画定型に登録";p.options[9].first=L"表示中の静止画を別履歴へ";
    }
  } else if (kind == 3) {
    p.options = {{L"バックアップ作成", L"DB・設定・原画像を複製"},
                 {L"最新バックアップの復元", L"別のフォルダーへ展開"},
                 {L"保存先を開く", L"実行フォルダー"},
                 {L"サムネイルを消去", L"次の表示時に再生成"},
                 {L"画像の定型文", L"画像ライブラリを開く"},
                 {L"設定へ", L"一般・外観・保存"},
                 {L"全履歴の削除…", L"ピンを含む保存履歴"},
                 {L"ファイルのドロップ受付",L"画像取り込み・パス情報の記録"},
                 {L"バックアップ世代一覧",L"世代を選んで別フォルダーへ復元・上限設定"}};
  } else if (kind == 4) {
    bool on = startup(false, false);
    p.options = {{on ? L"自動起動を解除" : L"自動起動を有効化",
                  L"Windows 起動フォルダーを変更"},
                 {L"設定へ戻る", L"通常は外部書込なし"}};
  } else {
    p.options = {
        {L"全件", L"絞り込みを解除"},
        {L"ピンのみ", L"固定した履歴"},
        {L"URL を検索", L"https:// を含む項目"},
        {L"次の36件", L"過去の履歴"},
        {L"前の36件", L"新しい履歴"},
        {L"コピー元で絞り込み", wide(sourceFilter)},
        {L"期間", period ? std::to_wstring(period) + L" 日以内" : L"すべて"},
        {L"本文の長さ",
         minChars ? std::to_wstring(minChars) + L" 字以上" : L"制限なし"},
        {L"検索の一致方法", strictSearch ? L"厳密：文字をそのまま比較" : L"標準：大小文字を区別しない"},
        {L"カレンダーから日付を選択", dayEnd ? p.dateFilterLabel : L"選んだ日だけを表示"}};
  }
  p.form(kind == 0 ? 1 : 6,
         std::array<std::wstring, 6>{L"設定", L"ツールと履歴管理", L"画像編集",
                                     L"データ管理", L"自動起動  /  明示設定",
                                     L"絞り込み"}[kind]);
  p.editorMenu = kind == 2;
}
void copyText(std::wstring text, bool paste) {
  DWORD seq{};
  if (text.empty() || !publish(p.hwnd, utf8(text), &seq)) {
    issue();
    return;
  }
  if (paste && target.window && hasTray) {
    auto dest = target;
    hide();
    if (dest.paste(seq))
      return;
    p.show();
  }
  p.notify(paste ? L"貼付先を確認できず、コピーのみ完了" : L"コピーしました");
}
void ocr(std::shared_ptr<Image> image, Id id, bool preferEnglish = false) {
  const bool useEnglish = preferEnglish || english;
  if (!image)
    return;
  if (!ocrAvailable(useEnglish)) {
    p.notify(L"選択した言語の Windows OCR が利用できません");
    return;
  }
  // A pending operation is a page, not a 3-second toast. A hidden/cancelled
  // result must not mutate an unrelated image's index or replace a new page.
  const auto ticket = p.workspace.epoch + 1;
  const bool indexOriginal = !temporary && id > 0 && id == activePicture &&
                             image == working && !edited;
  if (!worker.background(p.hwnd, [this, image, id, en = useEnglish, ticket, indexOriginal] {
        std::wstring result;
        bool failed = false;
        try {
          result = recognize(*image, en);
        } catch (...) {
          failed = true;
        }
        // Only recognized text enters this small local engine. An optional
        // translation failure cannot invalidate successful OCR.
        local::Result translated;
        try { translated=local::translate(result); }
        catch (...) { translated={}; }
        return [this, result = std::move(result), translated=std::move(translated),
                id, ticket, indexOriginal, failed] {
          if (!p.workspace.accepts(ticket, p.page, IsWindowVisible(p.hwnd) != FALSE, closing))
            return;
          if (failed || result.empty()) {
            p.options = {{L"一覧へ戻る", L"結果は保存されていません"}};
            toolPage = 11;
            p.form(6, failed ? L"OCR 失敗：画像形式と言語を確認" : L"認識できる文字がありません");
            return;
          }
          p.form(ui::Workspace::result, L"OCR 完了  /  原文と訳文", result);
          p.translationStatus = translated.tooLong ? L"長文のため簡易訳なし  /  手入力・貼付可" :
              !translated.translated ? L"辞書に該当なし  /  手入力・貼付可" :
              translated.unknown ? L"英→日 端末内の簡易訳  /  未対応の文は原文のまま" :
                                   L"英→日 端末内の簡易訳  /  内容を確認・編集できます";
          if (!translated.text.empty()) {
            if (!SetWindowText(p.fields[3],translated.text.c_str()))
              p.translationStatus=L"訳文を表示できません  /  手入力・貼付可";
            SendMessage(p.fields[3], EM_EMPTYUNDOBUFFER, 0, 0);
          }
          p.refresh();
          if (!indexOriginal || temporary || id != p.selected() || id != activePicture)
            return;
          indexer.preferManual(id);
          if (!worker.submit([this, id, text = utf8(result)](Store &db) {
                auto r = db.annotate(id, text);
                return [this, ok = r.index() == 1] {
                  if (!ok)
                    issue();
                };
              }, true))
            issue();
        };
      })) {
    p.notify(L"別の処理が進行中です");
    return;
  }
  p.form(ui::Workspace::reading, useEnglish ? L"文字認識  /  英語" : L"文字認識  /  日本語");
}
// A completion must own the current selection, search, page and clipboard.
// Never route these actions through the paste queue or SendInput.
std::uint64_t textSerial{};
ui::TextTicket textTicket(ui::TextAction action) const {
  return {p.revision, textSerial, generation,
          action == ui::TextAction::compare ? 0u : std::uint32_t(GetClipboardSequenceNumber())};
}
std::optional<ui::TextPlan> textPlan(ui::TextAction action) const {
  if (closing || p.page || p.detail || p.tab || p.loading || p.rangeGesture ||
      !IsWindowVisible(p.hwnd) || GetForegroundWindow() != p.hwnd) return {};
  return ui::planText(p.batch, p.visibleIds(), action, temporary || p.ephemeral);
}
void batchText(ui::TextAction action) {
  ++textSerial;
  const auto plan = textPlan(action);
  const bool compare = action == ui::TextAction::compare;
  if (!plan) {
    p.notify(compare ? L"比較するテキストを2件選んでください" : L"通常のテキスト履歴を選んでください");
    return;
  }
  const auto ticket = textTicket(action);
  if (!compare && !ticket.clipboard) {
    p.notify(L"クリップボードの確認に失敗しました");
    return;
  }
  if (!worker.submit([this,plan=*plan,ticket,compare](Store &db) {
        auto result = ui::collectText(plan,[&db](Id id) { return db.read(id); });
        return [this,plan,ticket,compare,result=std::move(result)]() mutable {
          if (textPlan(plan.action) != plan || ticket.serial != textSerial) return;
          if (!ticket.current(textTicket(plan.action),plan.action)) {
            p.notify(L"選択またはクリップボードの変更により中止しました");
            return;
          }
          if (result.error != ui::TextError::ok) {
            if (result.error == ui::TextError::tooBig || result.error == ui::TextError::tooManyLines)
              p.notify(compare ? L"比較は合計256 KiB・各1,024行までです" : L"連結は改行を含めて16 MiBまでです");
            else
              p.notify(L"選択した履歴をすべて読み取れないため中止しました");
            return;
          }
          if (compare) {
            const bool same = result.value.empty();
            auto body = same ? L"差分はありません（改行形式の違いを除く）" : wide(result.value);
            if (body.empty()) { p.notify(L"文字形式を確認できません"); return; }
            p.form(ui::Workspace::comparison,L"行差分  /  上の履歴 → 下の履歴",std::move(body));
            return;
          }
          if (publish(p.hwnd,Payload{std::move(result.value)},nullptr,ticket.clipboard))
            p.notify(plan.action==ui::TextAction::down ? L"上から下へ連結してコピーしました" :
                                                         L"下から上へ連結してコピーしました");
          else p.notify(L"コピーできませんでした。クリップボードを確認してください");
        };
      })) p.notify(L"処理中です。少し待ってからやり直してください");
}
void combine(bool enqueue) {
  ++textSerial;
  if(!p.batch.carried.empty()){p.notify(L"ページ横断選択は連結コピー・2件比較のみです");return;}
  if (temporary || p.tab != 0 || p.batch.ids.empty()) {
    p.notify(L"テキスト履歴を「複数選択」で指定してください");
    return;
  }
  auto ids = p.batch.ids;
  std::sort(ids.begin(), ids.end());
  if (!fifo)
    std::reverse(ids.begin(), ids.end());
  if (!worker.submit([this, ids, enqueue, token = generation, revision = p.revision, serial = textSerial](Store &db) {
        std::vector<std::wstring> values;
        size_t size = 0;
        for (auto id : ids) {
          auto r = db.read(id);
          if (!r.index())
            break;
          auto s = std::get_if<std::string>(&std::get<1>(r).payload);
          if (!s || (size += s->size()) > 16 * 1024 * 1024)
            break;
          values.push_back(wide(*s));
        }
        return [this, values = std::move(values), ids, enqueue, token, revision, serial] {
          if (serial != textSerial) return;
          if (temporary || token != generation || p.revision != revision || p.rangeGesture ||
              !p.batch.active() || p.batch.ids.size() != ids.size() ||
              !std::all_of(ids.begin(),ids.end(),[&](Id id){ return p.batch.has(id); }))
            return;
          if (ids.size() != values.size()) {
            issue();
            return;
          }
          if (enqueue) {
            queue.replace(std::move(values));
            menu(1);
            p.notify(L"キューを作成しました");
          } else {
            std::wstring all;
            for (auto &s : values) {
              if (!all.empty())
                all += L"\r\n";
              all += s;
            }
            p.form(4, L"まとめて再利用", all);
          }
        };
      }))
    issue();
}
void turnPage(bool next,bool selectionPage=false) {
  if(selectionPage && (temporary||p.ephemeral||p.tab!=0||p.batch.tab!=0||p.batch.confirm||
       p.loading||p.rangeGesture||p.page||p.detail))return;
  if(selectionPage && p.batch.total()>512){p.notify(L"横断選択は512件までです");return;}
  if (next) {
    if (p.rows.size() < 36) {
      p.notify(L"最終ページです");
      return;
    }
    pages[p.tab].push_back(before[p.tab]);
    before[p.tab] = p.rows.back().id;
  } else {
    if (pages[p.tab].empty()) {
      p.notify(L"先頭ページです");
      return;
    }
    before[p.tab] = pages[p.tab].back();
    pages[p.tab].pop_back();
  }
  saved[p.tab] = 0;
  if(selectionPage){if(p.batch.carry())reload(true);return;}
  returnList();
}
Limits pendingLimits;
void showOcrSettings() {
  toolPage = 13; // 12 belongs to the canvas export menu
  auto token = indexer.capture();
  std::wstring note = token ? L"登録 " + std::to_wstring(token->saved.load()) +
      L" / 省略 " + std::to_wstring(token->skipped.load()) +
      L" / 失敗 " + std::to_wstring(token->failed.load()) :
      autoOcr ? L"監視停止中または一時履歴" : L"手動認識のみ";
  p.options = {
      {L"認識言語を切替", std::wstring(english ? L"英語" : L"日本語") +
               (ocrAvailable(english) ? L" / 言語あり" : L" / OCR 利用不可")},
      {autoOcr ? L"自動 OCR を停止" : L"自動 OCR を設定…",
       autoOcr ? L"保存済みの文字は保持" : L"既定オフ / 新しい画像のみ"},
      {L"画像内の文字を検索", L"画像タブの検索欄へ"},
      {L"今の集計を更新", note},
      {L"設定へ戻る", L"テーマ・操作・保存"}};
  p.form(6,L"OCR と画像検索");
}
void updateOcr(bool enable, bool en) {
  const bool wasAuto = autoOcr, wasEnglish = english;
  autoOcr = enable;
  english = en;
  try { savePrefs(); }
  catch (...) {
    autoOcr = wasAuto && enable;
    english = wasEnglish;
    if (!enable && wasAuto) {
      resetIndex(GetClipboardSequenceNumber());
      showOcrSettings();
      p.heading = L"今回のみ停止：保存に失敗しました";
    } else p.heading = L"保存失敗：変更していません";
    p.refresh(); return;
  }
  // Cancel queued/late OCR work. Do not cancel pending clipboard captures.
  resetIndex(GetClipboardSequenceNumber());
  showOcrSettings();
}
void option(int i) {
  if(toolPage==21){
    if(i==0){menu(3);return;}if(i==1){loadGenerations();return;}
    if(i==2||i==3){auto next=backupPolicy;
      if(i==2)next.countIndex=(next.countIndex+1)%5;else next.sizeIndex=(next.sizeIndex+1)%5;
      auto text=next.encode();atomic_save(root()/L"backup-limits.txt",Bytes(text.begin(),text.end()),true);
      backupPolicy=next;generationMenu();return;}
    if(i==4){if(backupPage)--backupPage;generationMenu();return;}
    if(i==5){if((backupPage+1)*8<backupRows.size())++backupPage;generationMenu();return;}
    auto index=backupPage*8+std::size_t(i-6);if(i<6||index>=backupRows.size())return;
    const auto& row=backupRows[index];if(!row.available){p.notify(L"この世代は復元できません");return;}
    // Only generated, validated names are retained; never a user-supplied path.
    snapshotTask(true,row.name);return;
  }
  if (toolPage == 13) {
    if (i == 0) {
      if (autoOcr && !ocrAvailable(!english)) {
        p.heading = L"変更先の OCR 言語が必要です";
        p.refresh(); return;
      }
      updateOcr(autoOcr,!english);
    } else if (i == 1) {
      if (autoOcr) { updateOcr(false,english); return; }
      if (temporary || paused || !ocrAvailable(english)) {
        p.heading = L"通常の監視と対応 OCR が必要です";
        p.refresh(); return;
      }
      p.form(ui::Workspace::consent,L"画像の文字を自動で検索登録");
    } else if (i == 2) {
      if (temporary) {p.heading=L"一時履歴は検索登録の対象外です"; p.refresh(); return;}
      p.tab=1; before[1]=0; pages[1].clear(); pinnedOnly=false;
      period=0; clearDate(); sourceFilter.clear(); minChars=0;
      p.muting=true; SetWindowText(p.search,L""); p.muting=false;
      returnList(); SetFocus(p.search);
    } else if (i == 3) showOcrSettings();
    else if (i == 4) menu(0);
    return;
  }
  if (toolPage == 9) {
    if (i>1) return;
    menu(0);
    if (i == 1) {
      auto l = pendingLimits;
        if (!worker.submit(
                [this, l](Store &db) {
                  auto result = db.configure(l);
                  return [this, l, ok = result.index() == 1] {
                    if (ok) {
                      limits = l;
                      menu(0);
                      p.notify(L"上限を更新しました");
                    } else
                      issue();
                  };
                },
                true))
          issue();
    }
    return;
  }
  if (toolPage == 8) {
    menu(3);
    if (i == 1 && !worker.submit([this](Store &db) {
          return [this, ok = db.clear_history().index() == 1] {
            if (!ok) {
              issue();
              return;
            }
            p.batch.clear();
            queue.clear();
            saved = {};
            before = {};
            pages = {};
            returnList();
            p.notify(L"全履歴を削除しました");
          };
        }, true))
      issue();
    return;
  }
  if(toolPage==15){
    if(i==1)shelfMutation(4);else shelfOptions();return;
  }
  if(toolPage==14){
    if(!shelfEditTarget || !shelfManaging || temporary)return;
    auto row=*shelfEditTarget;
    if(!i){images(shelfStart);return;}
    if(shelfRemoved){if(i==1)shelfMutation(5);return;}
    if(i==1)p.form(ui::Workspace::shelfEdit,L"表示名・分類  /  "+row.file.filename().wstring(),L"",wide(row.labels.name),wide(row.labels.group));
    if(i==2||i==3)shelfMutation(i);
    if(i==4){
      toolPage=15;p.options={{L"取り消す",L"変更しません"},{L"この画像を棚から外す",row.file.filename().wstring()}};
      p.form(6,L"確認  /  "+(row.labels.name.empty()?row.file.filename().wstring():wide(row.labels.name)));
    }
    return;
  }
  if (toolPage == 7) {
    if (i == 0) {
      const auto dir=root() / L"ImageSnippets";
      if (ui::image_shelf::safeDirectory(dir)) showFolder(dir);
      else p.notify(L"画像定型がまだありません");
      return;
    }
    if (i == 1) {
      p.form(ui::Workspace::shelfFilter,L"画像定型を絞り込む",L"",wide(shelfQuery));
      return;
    }
    if (i == 2) {
      if (temporary || !shelfIndexHealthy) {p.notify(L"現在は管理情報を編集できません");return;}
      shelfRemoved=false;shelfManaging=!shelfManaging;
      images(shelfStart);
      return;
    }
    if (i == 3) {shelfRemoved=false; shelfManaging=false; shelfEditTarget.reset(); returnList(); return;}
    if(i==4){
      if(temporary || !shelfIndexHealthy){p.notify(L"現在は棚を変更できません");return;}
      shelfRemoved=!shelfRemoved;shelfManaging=shelfRemoved;images();return;
    }
    if (i < 5) return;
    const auto end=std::min(shelfStart+shelfPage,shelf.size());
    const auto index=shelfStart+size_t(i-5);
    if (index>=end) {
      if (index==end && shelfStart) images(shelfStart-shelfPage);
      else if (index==end+1 && end<shelf.size()) images(end);
      return;
    }
    if(!shelfIndexHealthy){p.notify(L"管理情報を読み取れないためコピー・整理を中止しました。フォルダーで確認してください");return;}
    const auto &row=shelf[index];
    if (shelfManaging) {
      if (temporary || !shelfIndexHealthy) return;
      shelfEditTarget=row;
      shelfBefore=index?std::optional<ShelfRow>{shelf[index-1]}:std::nullopt;
      shelfAfter=index+1<shelf.size()?std::optional<ShelfRow>{shelf[index+1]}:std::nullopt;
      for(auto *target:{&shelfEditTarget,&shelfBefore,&shelfAfter})if(*target)
        (*target)->stamp=ui::image_shelf::identity((*target)->file);
      if(!shelfEditTarget->stamp){p.notify(L"画像の状態を確認できません");return;}
      shelfOptions();
    } else shelfCopy(row.file);
    return;
  }
  if (toolPage == 0) {
    switch (i) {
    case 0:
      p.dark = !p.dark;
      break;
    case 1:
      p.fontSize = p.fontSize == 17 ? 13 : p.fontSize + 2;
      break;
    case 2:
      p.step = p.step == 36 ? 40 : p.step == 40 ? 32 : 36;
      break;
    case 3:
      p.autoHide = !p.autoHide;
      break;
    case 4:
      p.form(ui::Workspace::shortcut,L"呼び出しキーを変更",L"",wide(summon.value.name()));
      SendMessage(p.fields[0],EM_SETSEL,0,-1);
      return;
    case 5:
      p.notices = !p.notices;
      break;
    case 6: {
      p.form(ui::Workspace::retention,L"保存上限と保持期間");
      const std::uint64_t v[]={limits.texts,limits.images,limits.files,limits.image_bytes,limits.age_days};
      for (int j=0;j<5;++j) SetWindowText(p.fields[j],std::to_wstring(v[j]).c_str());
      return;
    }
    case 7: {
      std::wstring lines;
      for (auto &e : excluded)
        lines += e + L"\r\n";
      editOption = 2;
      p.form(5, L"除外する EXE 名を 1 行に 1 件", lines);
      return;
    }
    case 8:
      cancelRamSearch();
      temporary = !temporary;
      resetCapture();
      cancelPaste();
      memory.clear();
      sourceFilter.clear();period=0;minChars=0;pinnedOnly=false;clearDate();
      for(auto &v:before)v=0;for(auto &v:pages)v.clear();
      sourceTemplate.clear();
      p.muting = true;
      SetWindowText(p.search, L"");
      p.muting = false;
      for (auto control : p.fields)
        SendMessage(control, EM_EMPTYUNDOBUFFER, 0, 0);
      p.batch.clear();
      queue.clear();
      p.tab = 0;
      status();
      returnList();
      return;
    case 9:
      showOcrSettings();
      return;
    case 10:
      menu(4);
      return;
    case 11:
      showFolder(library->dir / "pictures");
      return;
    case 12:
      menu(3);
      return;
    case 13:
      p.form(
          4, L"Clipvionyx  0.14.0 Preview",
          L"Windows x64   /   SQLite "
          L"3.55."
          L"0\r\n履歴・設定・バックアップは平文です。\r\n自動起動だけが明示操作"
          L"で外部リンクを作成します。\r\nCtrl+Alt+V 呼出し（初期値）   F6 "
          L"操作選択\r\nCtrl+C コピー   Enter は設定で切替   F2 ピン\r\nCtrl+N "
          L"定型登録   Ctrl+E 編集\r\nCtrl+Shift+Enter 順送り   Ctrl+, 設定");
      return;
    }
    savePrefs();
    menu(0);
    return;
  }
  if (toolPage == 1) {
    if (i < 2 || i == 10) {
      if (i == 10 && !ocrAvailable(true)) {
        p.heading=L"英語の Windows OCR が必要です";
        p.refresh();
        return;
      }
      auto im = region(p.hwnd, i == 1);
      if (!im)
        return;
      if (i != 1)
        ocr(std::make_shared<Image>(std::move(*im)), 0, i==10);
      else {
        auto b = im->bytes.data() + 40;
        p.form(4, L"取得した色",
               colorText(wide(detail::hex({b[2], b[1], b[0], 255}, false))));
      }
    }
    if (i == 2)
      p.form(9, L"HEX または RGB を変換", L"#00766B");
    if (i == 3)
      p.form(3, L"テキスト加工");
    if (i == 4) {
      fifo = !fifo;
      savePrefs();
      menu(1);
    }
    if (i == 5) {
      if (temporary) { p.notify(L"保存済みのテキスト履歴のみ利用できます"); return; }
      p.tab=0;
      returnList();
      p.action(56);
    }
    if (i == 6)
      command(58);
    if (i == 7) {
      queue.clear();
      menu(1);
    }
    if (i == 8 || i == 9)
      turnPage(i == 8);

    if (i == 11) {
      p.pause();
      menu(1);
    }
    if (i == 12)
      menu(0);
    if (i == 13)
      quit();
    return;
  }
  if(toolPage==18&&validImage()){
    if(i==4){openCanvas();return;}
    if(i==2){Image still=*working;still.original.reset();if(publish(p.hwnd,still))p.notify(L"先頭面を静止画としてコピーしました");else issue();return;}
    if(i>=0&&i<=3){exportImage(12+i);return;}
  }
  if ((toolPage == 2 || toolPage == 12) && validImage()) {
    if (toolPage == 12) i = i==4 ? 12 : i+6;
    if(i==12){toolPage=18;p.options={{L"原形式を別保存",L"取り込み時の全バイトを Exports に保存"},
        {L"原本ファイルをコピー",L"ファイル貼付先用・上書きなし"},
        {L"先頭面を画像コピー",L"明示的な静止画・動画や複数面にはなりません"},
        {L"BMP に別出力",L"先頭面 / 24 bit・透明部分は白"},
        {L"画像編集へ戻る",L"画像は変更しません"}};
      p.form(6,L"出力方法の選択");return;}
    if (temporary && i >= 6 && i < 10) {
      p.notify(L"一時履歴からディスクには書き出せません");
      return;
    }
    if (i == 11) { openCanvas(); return; }
    if (i == 1 || i == 7) { canvasAction(i == 1 ? 131 : 137); return; }
    if (i <= 5) {
      auto w = std::to_wstring(working->width),
           h = std::to_wstring(working->height);
      editOption = i;
      p.form(7, p.options[i].second + L"   (" + w + L" × " + h + L")",
             i == 5 ? L"0 0 Text" :
             i == 4 ? L"0 0 " + std::to_wstring(working->width-1) + L" " +
                                std::to_wstring(working->height-1) :
                      L"0 0 " + w + L" " + h);
      return;
    }
    if (i == 6 || i == 8) {
      exportImage(i);
      return;
    }
    if (i == 9) {
      if (temporary || activePicture <= 0) {
        p.notify(L"一時画像は履歴に保存できません");
        return;
      }
      auto im = working;
      if (!worker.submit(
              [this, im, source = activePicture, ticket = p.workspace.epoch](Store &db) {
                auto copy=*im;copy.original.reset();auto r = db.append({now(), 0, "Clipvionyx", Origin::edited, std::move(copy), source});
                return [this, ticket, ok = r.index() == 1] {
                  if (ticket != p.workspace.epoch || closing) return;
                  if (ok) {
                    returnList();
                    p.notify(L"別の画像履歴に保存しました");
                  } else
                    p.notify(L"原本を残して保存できません。容量・件数を確認するかPNG出力を使用");
                };
              },
              true))
        issue();
      return;
    }
    if (i == 10 && !p.rows.empty()) {
      p.rows[p.index].image = working;
      p.form(0, L"");
      p.detail = true;
    }
    return;
  }
  if (toolPage == 3) {
    if(i==7){openDrop();return;}
    if (i == 6) {
      toolPage = 8;
      p.options = {{L"キャンセル", L"履歴を保持"},
                   {L"ピンを含め全削除", L"定型文・バックアップは保持"}};
      p.form(6, L"保存履歴の削除  /  元に戻せません");
      return;
    }
    if (i<=1) {snapshotTask(i==1);return;}
    if(i==8){loadGenerations();return;}
    if (i == 2)
      showFolder(root());
    if (i == 3) {
      auto path = library->dir / "thumbnails";
      detail::require(
          !(GetFileAttributes(path.c_str()) & FILE_ATTRIBUTE_REPARSE_POINT));
      for (auto &file : fs::directory_iterator(path))
        if (file.path().filename().wstring().size() == 79 &&
            file.path().extension() == L".bmp" && file.is_regular_file())
          fs::remove(file.path());
      p.notify(L"キャッシュを消去しました");
    }
    if (i == 4)
      images();
    if (i == 5)
      menu(0);
    return;
  }
  if (toolPage == 4) {
    if (!i)
      startup(!startup(false, false), true);
    menu(0);
    return;
  }
  if (toolPage == 5) {
    if (i == 5) {
      editOption = 3;
      p.form(5, L"コピー元のアプリ名（部分一致）", wide(sourceFilter));
      return;
    }
    if(i==1 && temporary){p.notify(L"一時履歴はピン留めできません");return;}
    if (i == 9 && p.tab!=3) {
      openCalendar();return;
    }
    if (i == 8) { strictSearch=!strictSearch; before[p.tab]=0; pages[p.tab].clear(); returnList(); return; }
    if (i == 6 || i == 7) {
      if (i == 6) {
        clearDate();period = period == 0 ? 1 : period == 1 ? 7 : period == 7 ? 30 : 0;
      }
      else
        minChars = minChars == 0 ? 100 : minChars == 100 ? 500 : 0;
      before[p.tab] = 0;
      pages[p.tab].clear();
      returnList();
      return;
    }
    if (i == 3 || i == 4) {
      turnPage(i == 3);
      return;
    }
    if (i == 0) {
      sourceFilter.clear();
      strictSearch=false;clearDate();
      period = 0;
      minChars = 0;
    }
    pinnedOnly = i == 1;
    p.muting = true;
    SetWindowText(p.search, i == 2 ? L"https://" : L"");
    p.muting = false;
    before[p.tab] = 0;
    pages[p.tab].clear();
    returnList();
  }
}
static Millis now() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(
             std::chrono::system_clock::now().time_since_epoch())
      .count();
}
void showFolder(const fs::path &path) {
  ShellExecute(p.hwnd, L"open", path.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}
Action ack(Ack result, std::wstring text) {
  return [this, ok = result.index() == 1, text] {
    if (!ok) {
      issue();
      return;
    }
    returnList();
    p.notify(text);
  };
}
void command(int id) {
  if(p.page==6&&toolPage==20){
    if(id==201&&pendingSnippetDelete){auto target=*pendingSnippetDelete;pendingSnippetDelete.reset();
      if(!worker.submit([this,target](Store& db){return ack(db.erase_unchanged(target),L"定型文を削除しました");},true))issue();}
    else if(id==200||id==90){pendingSnippetDelete.reset();returnList();}return;
  }
  if(!p.page&&!p.detail&&p.tab==3&&id==190){
    menuSnippet.reset();if(!p.rows.empty()&&p.index>=0&&size_t(p.index)<p.rows.size()){
      const auto& e=p.rows[p.index];menuSnippet=Snippet{e.id,utf8(e.group),utf8(e.title),{}};}
    toolPage=19;p.options={{L"選択中のグループだけ表示",L"空欄グループも選択可能"},{L"すべてのグループ",L"絞り込みを解除"},
      {L"同じグループで一つ前へ",L"手動順に切り替えます"},{L"同じグループで一つ後へ",L"手動順に切り替えます"},{L"戻る",L"変更しません"}};
    p.form(6,L"定型文グループ・並び");return;
  }
  if(p.page==6&&toolPage==19){
    auto finish=[&]{p.form(0,L"");pages[3].clear();before[3]=0;reload();};
    if(id==90||id==204){returnList();return;}if(id==201){snippetGroup.reset();finish();return;}
    if(id==200||id==202||id==203){if(!menuSnippet){p.notify(L"対象の定型文がありません");return;}
      auto e=*menuSnippet;auto group=e.group;
      if(id==200){snippetGroup=group;finish();return;}
      order=3;savePrefs();
      if(!worker.submit([this,k=e.id,group,up=id==202](Store& db){bool ok=db.move_snippet(k,group,up).index()==1;
        return [this,ok]{returnList();p.notify(ok?L"同じグループ内で並び替えました":L"端にあるか、対象が変更されています");};},true))issue();return;}
    return;
  }
  if(p.page==ui::Workspace::dropReport){if(id==90){if(stagedDrop){toolPage=16;reviewDrop();}else openDrop();}return;}
  if(!p.page&&!p.detail&&p.tab<3&&!p.batch.active()&&id==189){openDrop();return;}
  if(dropPage()){
    if(dropResult){
      if(id==90){cancelDrop();returnList();return;}
      int i=id-200;if(i<0||size_t(i)>=dropLinks.size())return;
      auto dest=dropLinks[i];if(dest==-3){p.form(ui::Workspace::dropReport,L"取り込み結果",dropReport);return;}cancelDrop();
      if(dest==-1){openDrop();return;}
      if(dest>=0){
        p.tab=dest;before[dest]=0;pages[dest].clear();sourceFilter.clear();period=0;minChars=0;pinnedOnly=false;clearDate();
        p.muting=true;SetWindowText(p.search,L"");p.muting=false;
      }
      returnList();return;
    }
    if(id==200){if(stagedDrop){if(stagedDrop->entries.empty()){openDrop();}else commitDrop();}return;}
    if(id==201&&stagedDrop){openDrop();return;}
    if(id==201||id==90){cancelDrop();returnList();return;}
    if(stagedDrop&&id>=202){
      auto count=std::min(std::size_t(8),stagedDrop->preview.size()-dropOffset);
      if(id==202+int(count)&&dropOffset>=8){dropOffset-=8;reviewDrop();}
      else if(id==203+int(count)&&dropOffset+count<stagedDrop->preview.size()){dropOffset+=count;reviewDrop();}
      else if(id<202+int(count)){auto& row=stagedDrop->preview[dropOffset+id-202];p.form(ui::Workspace::dropReport,L"取り込み予定：詳細",row.name+L"\r\n"+row.detail);}
    }
    return;
  }
  if(!p.page&&!p.detail&&p.tab<3&&!p.batch.active()&&id==188){openCalendar();return;}
  if(!p.page&&(id==171||id==172)){turnPage(id==172,true);return;}
  if (p.page==ui::Workspace::shelfEdit) {shelfEditCommand(id);return;}
  if (p.page==ui::Workspace::shelfFilter) {
    if (id==90) {images(shelfStart);return;}
    if (id==91) {
      auto value=utf8(p.field(0));
      if (!ui::image_shelf::field(value,ui::image_shelf::maxLabel)) {
        p.notify(L"絞り込みは240バイト以内で入力してください");return;
      }
      shelfQuery=std::move(value);
    } else if (id==92) shelfQuery.clear();
    else return;
    images();
    return;
  }
  if(id==90 && p.page==6 && (toolPage==14||toolPage==15)){images(shelfStart);return;}
  if (id==90 && p.page==6 && toolPage==7) {
    shelfRemoved=false; shelfManaging=false; shelfEditTarget.reset(); returnList(); return;
  }
  if (p.page==ui::Workspace::calendar) {
    bool requestCount=false;
    if(id==90){menu(5);return;}
    if(id==92||id==93){if(p.visibleMonth.step(id==92?-1:1))showMonth();return;}
    if(id==94) clearDate();
    else {
      calendar::Month chosen=p.visibleMonth;int day=id-150;
      std::optional<std::pair<Millis,Millis>> endToday;
      if(id>=95&&id<=97){
        SYSTEMTIME t{};GetLocalTime(&t);calendar::Month m{t.wYear,t.wMonth};
        auto date=calendar::offset(m,t.wDay,id==95?0:id==96?-1:-6);
        chosen=date.first;day=date.second;
        if(id==97){endToday=calendar::localBounds(m,t.wDay);if(!endToday)return;}
      }
      auto bounds=calendar::localBounds(chosen,day);
      if(!bounds){p.notify(L"この日付の範囲を決定できません");return;}
      dayStart=bounds->first;dayEnd=endToday?endToday->second:bounds->second;selectedMonth=chosen;selectedDay=day;period=0;
      p.dateFilterLabel=L"日付: "+std::to_wstring(selectedMonth.year)+L"/"+
        std::to_wstring(selectedMonth.month)+L"/"+std::to_wstring(selectedDay);
      if(endToday)p.dateFilterLabel+=L" から今日まで";
      else if(p.calendarCounts && chosen.year==p.visibleMonth.year && chosen.month==p.visibleMonth.month)
        p.dateFilterLabel+=std::wstring(L"（")+std::array<const wchar_t*,3>{L"テキスト",L"画像",L"ファイル"}[p.tab]+L" "+std::to_wstring((*p.calendarCounts)[day])+L"件）";
      else requestCount=true;
      p.dateFilterLabel+=L" / 日付絞り込み";
    }
    before[p.tab]=0;pages[p.tab].clear();returnList();
    if(requestCount){
      const auto m=selectedMonth;const int day=selectedDay,tab=p.tab;
      const auto start=dayStart,end=dayEnd;const bool ram=temporary;
      auto apply=[this,start,end,day,tab,ram](const Result<calendar::Counts>& c){
        if(closing||dayStart!=start||dayEnd!=end||temporary!=ram||p.tab!=tab)return;
        if(const auto* v=std::get_if<calendar::Counts>(&c)){
          const auto cut=p.dateFilterLabel.find(L" / ");
          if(cut!=p.dateFilterLabel.npos)p.dateFilterLabel.resize(cut);
          p.dateFilterLabel+=std::wstring(L" / ")+std::array<const wchar_t*,3>{L"テキスト",L"画像",L"ファイル"}[tab]+L" "+std::to_wstring((*v)[day])+L"件";p.refresh();
        }
      };
      if(ram){calendar::MonthRange r(m);calendar::Counts c{};
        for(const auto& [id,e]:memory)if(int(e->payload.index())==tab)r.add(c,e->utc_ms);apply(c);}
      else worker.submit([m,tab,apply](Store& db)->Action{
        auto c=db.counts(Kind(tab),m);return [c,apply]{apply(c);};
      });
    }
    return;
  }
  if (p.page == ui::Workspace::shortcut) { chooseShortcut(id); return; }
  if (p.page == ui::Workspace::consent) {
    if (id == 90) showOcrSettings();
    if (id == 91) {
      if (!temporary && !paused && !closing && ocrAvailable(english))
        updateOcr(true,english);
      else { p.heading=L"通常の監視と対応 OCR が必要です"; p.refresh(); }
    }
    return;
  }
  if (p.page == ui::Workspace::comparison) {
    if (id == 90) returnList();
    return;
  }
  if (p.page==ui::Workspace::retention && id==90) { menu(0); return; }
  if (p.page==ui::Workspace::retention && id==91) {
    std::uint64_t values[5]{};
    for (int j=0;j<5;++j) {
      const auto parsed=ui::retentionValue(p.field(j));
      if (!parsed) {
        p.heading=L"半角数字のみ入力してください";
        p.refresh();
        SetFocus(p.fields[j]);
        return;
      }
      values[j]=*parsed;
    }
    pendingLimits={values[0],values[1],values[2],values[3],values[4]};
    toolPage=9;
    p.options={{L"キャンセル",L"現在の上限を保持"},
               {L"上限を適用",L"超過分をすぐに削除します"}};
    const wchar_t *names[]={L"テキスト（件）",L"画像（件）",L"ファイル（件）",
                            L"画像の総容量（バイト）",L"保持期間（日）"};
    for (int i=0;i<5;++i)
      p.options.emplace_back(names[i],values[i] ? std::to_wstring(values[i]) : L"無制限");
    p.form(6,L"保存上限の変更  /  元に戻せません");
    return;
  }
  if (id == 90 && p.page==8) sourceTemplate.clear();
  if (id == 90 && !p.ocrOrigin.empty()) {
    sourceTemplate.clear();
    p.form(ui::Workspace::result, L"OCR 完了  /  原文と訳文", p.ocrOrigin);
    return;
  }
  if (id == 139 && p.page == 1) {
    p.copyKeys = !p.copyKeys;
    try { savePrefs(); } catch (...) { p.copyKeys = !p.copyKeys; throw; }
    menu(0);
    return;
  }
  if (id == 140 && p.page == 2) {
    editing = 0;
    p.form(2, L"定型文を複製", p.field(2), p.field(0) + L"（コピー）", p.field(1));
    return;
  }
  if (p.page == ui::Workspace::canvas && id >= 120 && id <= 138) {
    canvasAction(id);
    return;
  }
  if (id == 90 && (p.page == ui::Workspace::resize || p.page == ui::Workspace::jpeg ||
                   p.page == 7 || (p.page == 6 && p.editorMenu))) {
    openCanvas();
    return;
  }
  if (id == 91 && p.page == ui::Workspace::resize) {
    const auto w=ui::number(p.field(0),32000000), h=ui::number(p.field(1),32000000);
    if (!w || !h || 1LL * *w * *h > 32000000) {
      p.notify(L"正の整数で合計3,200万画素以下を指定してください");
      return;
    }
    openCanvas({},1,std::to_wstring(*w)+L" "+std::to_wstring(*h));
    return;
  }
  if (id == 91 && p.page == ui::Workspace::jpeg) {
    auto n=ui::number(p.field(0),100);
    if (!n) { p.notify(L"品質は1～100で指定してください"); return; }
    quality = *n;
    exportImage(7);
    return;
  }
  if (p.page == ui::Workspace::result && id >= 110 && id <= 115) {
    auto original = p.field(2);
    if (id == 113) {
      p.ocrOrigin = original;
      p.form(4, L"原文のコピーを加工", original);
      return;
    }
    auto text = ui::ocrCopy(original, p.field(3), id <= 112 ? id-110 : id-114);
    if (!text) {
      p.heading = L"OCR 完了  /  訳文を入力してください";
      p.refresh();
      p.notify(L"訳文を入力してください");
      SetFocus(p.fields[3]);
      return;
    }
    p.heading = L"OCR 完了  /  原文と訳文";
    p.refresh();
    copyText(*text, id >= 114);
    return;
  }
  if (p.page == 6 && toolPage == 11 && id == 200) {
    returnList();
    return;
  }
  if (id >= 200) {
    option(id - 200);
    return;
  }
  if (id == 90) {
    if (p.detail || p.page == 3 || p.page == 4) {
      p.detail = false;
      p.form(0, L"");
      clearEdit();
      if (p.tab == 1)
        reload();
    } else
      returnList();
    return;
  }
  if (id == 50) {
    menu(0);
    return;
  }
  if (id == 52) {
    editing = 0;
    p.form(2, L"定型文を作成");
    return;
  }
  if (id == 53 && !p.rows.empty()) {
    auto &row = p.rows[p.index];
    if (p.tab == 3) {
      editing = row.id;
      p.form(2, L"定型文を編集", row.note, row.title, row.group);
    } else if (p.tab == 0)
      activate(5);
    return;
  }
  if (id == 54) {
    menu(5);
    return;
  }
  if (id == 55) {
    before[3] = 0;
    pages[3].clear();
    order = (order + 1) % 4;
    savePrefs();
    reload();
    p.notify(order == 0   ? L"新しい順"
             : order == 1 ? L"タイトル順"
                          : order==2 ? L"グループ順" : L"グループ内の手動順");
    return;
  }
  if (id == 145) {
    const auto ids = p.batch.ids;
    if (!p.batch.carried.empty() || !p.batch.confirm || p.tab != p.batch.tab || ids.empty() || p.loading ||
        ids.size() > p.rows.size() || p.page || p.detail) return;
    p.batch.confirm = false;
    for (auto key : ids) {
      auto row = std::find_if(p.rows.begin(),p.rows.end(),[&](auto &e){ return e.id == key; });
      if (row == p.rows.end() || row->pinned || (key < 0) != temporary) {
        p.notify(L"固定中または対象変更のため中止しました");
        p.batchChanged();
        return;
      }
    }
    if (temporary) {
      std::erase_if(memory, [&](auto &e){ return p.batch.has(e.first); });
      p.batch.clear();
      reload();
      p.notify(L"一時履歴から削除しました");
      return;
    }
    const auto tab = p.tab, token = generation;
    if (!worker.submit([this, ids, tab, token](Store &db) {
          const bool ok = db.erase_page(Kind(tab),ids).index() == 1;
          return [this,ok,token] {
            if (token == generation && !p.page && !p.detail)
              reload();
            if (!ok) issue();
            else p.notify(L"選択した履歴を削除しました");
          };
        },true)) issue();
    else {
      p.batch.clear();
      p.rows.clear();
      p.loading = true;
    }
    p.batchChanged();
    return;
  }
  if (id >= 148 && id <= 150) {
    batchText(id==148 ? ui::TextAction::down : id==149 ? ui::TextAction::up : ui::TextAction::compare);
    return;
  }
  if (id == 147) {
    if (!queue.empty()) {
      p.notify(L"順送りが残っています。ツールから解除してください");
      return;
    }
    combine(true);
    return;
  }
  if (id == 57) {
    combine(false);
    return;
  }
  if (id == 58) {
    if (queue.empty()) {
      if (p.batch.ids.empty())
        menu(1);
      else
        combine(true);
    } else {
      if (!delivery) {
        delivery = Delivery{queue.reserve(), target, p.revision,
                            GetClipboardSequenceNumber(), GetTickCount64() + 1500};
        sendReserved();
      }
    }
    return;
  }
  if (id == 59) {
    menu(1);
    return;
  }
  if (p.detail && p.tab == 1 &&
      (!working || !policy::validPreview(p.selected(), activePicture))) {
    returnList();
    p.notify(L"画像の選択が変わりました。もう一度選択してください");
    return;
  }
  if (p.detail && working && (id == 1 || id == 0)) {
    DWORD seq{};
    if (!publish(p.hwnd, *working, &seq)) {
      issue();
      return;
    }
    if (!id && target.window && hasTray) {
      hide();
      if (target.paste(seq))
        return;
      p.reload();
      p.show();
    }
    p.notify(L"コピーしました");
    return;
  }
  if (id == 64 && working) {
    openCanvas();
    return;
  }
  if (id == 65) {
    ocr(working, activePicture);
    return;
  }
  if (id == 66) {
    showFolder(p.tab == 2 ? library->dir : library->dir / "pictures");
    return;
  }
  if (id == 67) {
    activate(67);
    return;
  }
  if (id == 68) {
    images();
    return;
  }
  if (id >= 91 && id <= 97) {
    auto body = p.field(2);
    if (id == 95) {
      copyText(body, true);
      return;
    }
    if (id == 94) {
      std::wstring keys;
      std::map<std::wstring,bool> seen;
      size_t pos = 0;
      while ((pos = body.find(L"{{", pos)) != body.npos) {
        auto end = body.find(L"}}", pos + 2);
        if (end == body.npos)
          break;
        const auto key=body.substr(pos + 2,end-pos-2);
        if (key.empty() || key.find_first_of(L"=\r\n{}")!=key.npos) {
          p.notify(L"変数名に =・改行・波括弧は使えません");
          return;
        }
        if (seen.emplace(key,true).second) keys+=key+L"=\r\n";
        pos = end + 2;
      }
      if (keys.empty()) {
        p.notify(L"本文に {{名前}} の形式で挿入してください");
        return;
      }
      sourceTemplate=body;
      p.form(8, L"各行の = の右に値を入力", keys);
      return;
    }
    if (id != 91) {
      if (id == 92) {
        auto a = body.find_first_not_of(L" \t\r\n　");
        body =
            a == body.npos
                ? L""
                : body.substr(a, body.find_last_not_of(L" \t\r\n　") - a + 1);
      }
      if (id == 93)
        std::erase_if(body, [](auto c) { return c == 10 || c == 13; });
      if (id == 96)
        CharUpperBuff(body.data(), DWORD(body.size()));
      if (id == 97)
        CharLowerBuff(body.data(), DWORD(body.size()));
      SetWindowText(p.fields[2], body.c_str());
      return;
    }
    if (p.page == 4) {
      copyText(body, false);
      return;
    }
    if (p.page == 9) {
      p.form(4, L"カラーコード", colorText(body));
      return;
    }
    if (p.page == 8) {
      std::wistringstream lines(body);
      std::wstring line;
      detail::Fields values;
      while (std::getline(lines, line)) {
        if (line.ends_with(L"\r"))
          line.pop_back();
        auto eq = line.find(L'=');
        if (eq != line.npos)
          values[utf8(line.substr(0, eq))] = utf8(line.substr(eq + 1));
      }
      auto result=detail::expand(utf8(sourceTemplate), values);
      if (!result.index()) {
        p.notify(L"変数名・入力漏れ・展開後のサイズを確認してください");
        return;
      }
      sourceTemplate.clear();
      p.form(4,L"展開結果",wide(std::get<1>(result)));
      return;
    }
    if (p.page == 7 && working) {
      if (editOption == 6) {
        if (body.empty() || body.size()>512 || body.find_first_of(L"\r\n")!=body.npos) {
          p.notify(L"注釈は1行512文字以内で指定してください");
          return;
        }
        body = std::to_wstring(textOrigin.x) + L" " + std::to_wstring(textOrigin.y) + L" " + body;
      }
      openCanvas({},editOption == 6 ? 5 : editOption,body);
      return;
    }
    if (p.page == 5) {
      if (editOption == 3) {
        sourceFilter = utf8(body);
        before[p.tab] = 0;
        pages[p.tab].clear();
        returnList();
        return;
      }
      if (editOption == 2) {
        std::vector<std::wstring> names;
        std::wistringstream lines(body);
        std::wstring line;
        while (std::getline(lines, line)) {
          if (line.ends_with(L"\r"))
            line.pop_back();
          if (!line.empty())
            names.push_back(line);
        }
        auto b = utf8(body);
        atomic_save(root() / "exclude.txt", Bytes(b.begin(), b.end()), true);
        excluded = names;
        resetCapture();
        menu(0);
      }
      return;
    }
    if (body.empty() || temporary) {
      p.notify(L"本文を入力し、一時モードを解除してください");
      return;
    }
    if (p.page == 2) {
      Snippet s{editing, utf8(p.field(1)), utf8(p.field(0)), utf8(body)};
      if (s.name.empty()) {
        p.notify(L"タイトルを入力してください");
        return;
      }
      if (!worker.submit(
              [this, s](Store &db) {
                return ack(db.save(s), s.id ? L"定型文を更新しました"
                                            : L"定型文を登録しました");
              },
              true))
        issue();
    } else if (p.page == 3) {
      if (!worker.submit(
              [this, text = utf8(body)](Store &db) {
                return ack(
                    db.append({now(), 0, "Clipvionyx", Origin::edited, text}),
                    L"新しい履歴に保存しました");
              },
              true))
        issue();
    }
    return;
  }
  if (id <= 5)
    activate(id);
}
