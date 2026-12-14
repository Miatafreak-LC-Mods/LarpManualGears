// Checks the ini binding parser and the held-together logic. Built and run by test\run.cmd.
#include "../src/ManualGears.cpp"
static int fails = 0;
#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); fails++; } } while (0)
int main() {
    Bind b;
    CHECK(ParseBind("PAGEUP", &b) && b.n == 1 && b.len[0] == 1 && b.code[0][0] == VK_PRIOR);
    CHECK(ParseBind("pageup , pad_rb", &b) && b.n == 2 && b.code[1][0] == kPad + 9);
    CHECK(ParseBind("PAD_RB+PAD_X", &b) && b.n == 1 && b.len[0] == 2 && b.code[0][0] == kPad + 9 && b.code[0][1] == kPad + 14);
    CHECK(ParseBind("F9, PAD_RB + PAD_X, CTRL+SHIFT+F1", &b) && b.n == 3 && b.len[1] == 2 && b.len[2] == 3);
    CHECK(ParseBind("NONE", &b) && b.n == 0);
    CHECK(!ParseBind("PAD_RB+BOGUS", &b));
    CHECK(!ParseBind("A+B+C+D", &b));
    Bind up, down;
    ParseBind("PAD_RB+PAD_X", &up); ParseBind("PAD_X", &down);
    g_pad = {};                         CHECK(BindDown(up) == 0 && BindDown(down) == 0);
    g_pad.buttons = 0x4000;             CHECK(BindDown(up) == 0 && BindDown(down) == 1);     // X alone
    g_pad.buttons = 0x0200;             CHECK(BindDown(up) == 0 && BindDown(down) == 0);     // RB alone
    g_pad.buttons = 0x4200;             CHECK(BindDown(up) == 2 && BindDown(down) == 1);     // both: up has more
    ParseBind("PAD_LT+PAD_A", &up); g_pad = {}; g_pad.leftTrigger = 200; g_pad.buttons = 0x1000; CHECK(BindDown(up) == 2);
    printf(fails ? "%d FAILED\n" : "all binding checks passed\n", fails);
    return fails;
}
