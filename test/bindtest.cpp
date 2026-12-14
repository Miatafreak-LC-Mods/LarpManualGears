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
    // hiding the later buttons of a combination from the game: up = RB+Y
    {
        const WORD RB = 0x0200, Y = 0x8000, X = 0x4000;
        Bind u, d, tg; ParseBind("PAD_RB+PAD_Y", &u); ParseBind("PAD_X", &d); ParseBind("END", &tg);
        const Bind* const binds[] = { &u, &d, &tg };
        WORD h = 0;
        g_pad = {};                    h = HideMask(binds, 3, h); CHECK(h == 0);            // nothing held
        g_pad.buttons = X;             h = HideMask(binds, 3, h); CHECK(h == 0);            // an unrelated single binding is never hidden
        g_pad.buttons = RB;            h = HideMask(binds, 3, h); CHECK(h == Y);            // RB held: Y hidden before it is pressed
        g_pad.buttons = RB | Y;        h = HideMask(binds, 3, h); CHECK(h == Y);            // Y pressed: still hidden, RB visible
        g_pad.buttons = Y;             h = HideMask(binds, 3, h); CHECK(h == Y);            // RB let go first: Y stays hidden
        g_pad.buttons = 0;             h = HideMask(binds, 3, h); CHECK(h == 0);            // all released
        g_pad.buttons = Y;             h = HideMask(binds, 3, h); CHECK(h == RB);           // Y alone first: the game sees it (leave the car as usual)
        g_pad.buttons = 0;             h = HideMask(binds, 3, h); CHECK(h == 0);
        g_pad.buttons = RB | Y;        h = HideMask(binds, 3, h); CHECK(h == 0);            // both in the same tick: already seen, nothing to hide
        ParseBind("PAD_LT+PAD_Y", &u); g_pad = {}; g_pad.leftTrigger = 200; h = HideMask(binds, 3, 0); CHECK(h == Y);   // trigger as the first button
    }
    printf(fails ? "%d FAILED\n" : "all binding checks passed\n", fails);
    return fails;
}
