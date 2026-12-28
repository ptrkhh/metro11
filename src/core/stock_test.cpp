#include "check.h"
#include "stock.h"

int main() {
    const Stock full{true, EdgeSwipes{true, false}};
    CHECK(FormatStock(full) == "autohide=1\nleft=1\nright=0\n");
    CHECK(ParseStock(FormatStock(full)) == full);
    const Stock noSwipes{false, std::nullopt};
    CHECK(FormatStock(noSwipes) == "autohide=0\n");
    CHECK(ParseStock(FormatStock(noSwipes)) == noSwipes);
    CHECK(ParseStock("autohide=1\r\nleft=0\r\nright=0\r\n") == Stock{true, EdgeSwipes{false, false}});
    CHECK(ParseStock("autohide=0\nfuture=whatever\n") == noSwipes);   // keys from a newer version are ignored
    const Stock assist{false, EdgeSwipes{true, true}, true};
    CHECK(FormatStock(assist) == "autohide=0\nleft=1\nright=1\nassist=1\n");
    CHECK(ParseStock(FormatStock(assist)) == assist);
    CHECK(ParseStock("autohide=0\nassist=0\n") == Stock{false, std::nullopt, false});
    CHECK(!ParseStock("autohide=0\nassist=yes\n").has_value());
    CHECK(!ParseStock("").has_value());
    CHECK(!ParseStock("left=1\nright=1\n").has_value());      // no autohide
    CHECK(!ParseStock("autohide=1\nleft=1\n").has_value());   // left without right
    CHECK(!ParseStock("autohide=2\n").has_value());
    CHECK(!ParseStock("garbage").has_value());
}
