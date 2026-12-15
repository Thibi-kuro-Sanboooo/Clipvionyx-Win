#include <clipvionyx/core/store.hpp>
#ifdef CHECK_SQLITE
#include <sqlite3.h>
#endif
int main() {
    using namespace clipvionyx;
    Event event{1, 2, "", Origin::clipboard, std::string("日本語\r\n📎")};
    if (std::get<std::string>(event.payload).size()!=15 || Ack{}.index()!=0) return 1;
#ifdef CHECK_SQLITE
    if (sqlite3_libversion_number()!=3055000 || !sqlite3_compileoption_used("ENABLE_FTS5")
        || !sqlite3_compileoption_used("TEMP_STORE=3")) return 2;
#endif
}
