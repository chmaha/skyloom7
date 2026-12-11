#include "HexGui.hpp"
#include "HexGuiCommon.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>

namespace ambience
{

namespace
{
constexpr double kSetupX0 = 170, kSetupY0 = 24, kSetupX1 = 891, kSetupY1 = 476, kLevelsDy = 362;
}

HexGui::HexGui (const Bank& b, GuiHost& h) : AmbienceGui (b, h) {}

// Palette

void HexGui::makePalette()
{
    const Rgb grey { 0.5, 0.5, 0.5 };
    pal.main = mulc (th.bg0, 0.66);
    pal.mainEdge = mulc (th.bg0, 0.5);
    pal.mainLow = mulc (th.bg0, 0.32);
    pal.rim = mixc (pal.main, th.ac, 0.22);
    pal.hdrTop = mulc (th.pn, 1.06);
    pal.hdrBot = mulc (th.pn, 0.97);
    pal.foot = mulc (th.pn, 0.93);
    pal.advBar = mulc (th.pn, 0.77);
    pal.panel = mulc (th.pn, 0.9);
    pal.panelBot = mulc (th.pn, 0.83);
    pal.sepLine = mulc (th.pn, 1.55);
    pal.pill = mulc (th.pn, 1.13);
    pal.pillSel = mulc (th.pn, 1.45);
    pal.vsep = mulc (th.pn, 1.2);
    pal.track = mixc (pal.main, th.ac, 0.07);
    pal.trackPanel = mixc (pal.panel, th.ac, 0.1);
    pal.bodyTop = mixc (mulc (th.kb, 1.07), grey, 0.04);
    pal.bodyBot = mulc (th.kb, 0.9);
    pal.bezel = mulc (th.kb, 0.55);
    pal.pointer = th.t2;
    pal.lcd = mixc (pal.main, th.ac, 0.045);
    pal.dotOff = mixc (pal.main, th.ac, 0.13);
    pal.dotOffHi = mixc (pal.main, th.t3, 0.1);
    pal.dotLine = mixc (pal.main, th.t3, 0.16);
    pal.sliderTrack = mixc (pal.main, th.ac, 0.12);
    pal.label = mulc (th.t1, 0.95);
    pal.dim = th.t3;
    {
        const double mean = (pal.dim.r + pal.dim.g + pal.dim.b) / 3.0;
        if (mean > 0 && mean < 0.56) pal.dim = mulc (pal.dim, 0.56 / mean);
    }
}




// Primitives (design coordinates, drawn with exact pixel coverage)

void HexGui::fillRect (double x0, double y0, double x1, double y1, Rgb c, double a)
{
    Gfx& g = *gfx;
    const double X0 = gsx (x0), X1 = gsx (x1), Y0 = gsy (y0), Y1 = gsy (y1);
    const int px0 = (int) std::floor (X0), px1 = (int) std::ceil (X1), py0 = (int) std::floor (Y0), py1 = (int) std::ceil (Y1);
    for (int py = py0; py < py1; ++py)
    {
        const double cy = std::min (py + 1.0, Y1) - std::max ((double) py, Y0);
        if (cy <= 0) continue;
        const double fx0 = std::min (px0 + 1.0, X1) - X0, fx1 = X1 - std::max (px1 - 1.0, X0);
        g.set (c.r, c.g, c.b, 1);
        if (px1 - px0 <= 1) { g.pixel (px0, py, a * cy * (X1 - X0)); continue; }
        g.pixel (px0, py, a * cy * fx0);
        g.pixel (px1 - 1, py, a * cy * fx1);
        if (px1 - px0 > 2)
        {
            g.set (c.r, c.g, c.b, a * cy);
            g.rect (px0 + 1, py, px1 - px0 - 2, 1);
        }
    }
    g.a = 1;
}

void HexGui::roundRect (double x0, double y0, double x1, double y1, double rad, Rgb c, double a)
{
    Gfx& g = *gfx;
    const double X0 = gsx (x0), X1 = gsx (x1), Y0 = gsy (y0), Y1 = gsy (y1), R = std::min (rad * sc, std::min (X1 - X0, Y1 - Y0) * 0.5);
    const int py0 = (int) std::floor (Y0), py1 = (int) std::ceil (Y1);
    for (int py = py0; py < py1; ++py)
    {
        const double yc = py + 0.5;
        const double cy = std::min (py + 1.0, Y1) - std::max ((double) py, Y0);
        if (cy <= 0) continue;
        double inset = 0;
        if (yc < Y0 + R) { const double d = Y0 + R - yc; inset = R - std::sqrt (std::max (0.0, R * R - d * d)); }
        else if (yc > Y1 - R) { const double d = yc - (Y1 - R); inset = R - std::sqrt (std::max (0.0, R * R - d * d)); }
        const double L = X0 + inset, Rr = X1 - inset;
        if (Rr <= L) continue;
        const int px0 = (int) std::floor (L), px1 = (int) std::ceil (Rr);
        g.set (c.r, c.g, c.b, 1);
        for (int px = px0; px < px1; ++px)
        {
            const double cov = std::min (px + 1.0, Rr) - std::max ((double) px, L);
            if (cov <= 0) continue;
            if (cov >= 1 && cy >= 1 && px > px0 && px < px1 - 1)
            {
                g.set (c.r, c.g, c.b, a);
                g.rect (px, py, px1 - 1 - px, 1);
                px = px1 - 2;
                continue;
            }
            g.set (c.r, c.g, c.b, 1);
            g.pixel (px, py, a * cov * cy);
        }
    }
    g.a = 1;
}

void HexGui::hline (double x0, double x1, double y, Rgb c, double a)
{
    Gfx& g = *gfx;
    const double t = std::max (1.0, std::floor (sc + 0.25));
    g.set (c.r, c.g, c.b, a);
    g.rect (std::floor (gsx (x0)), std::floor (gsy (y)), std::ceil (gsx (x1)) - std::floor (gsx (x0)), t);
    g.a = 1;
}

void HexGui::vline (double x, double y0, double y1, Rgb c, double a)
{
    Gfx& g = *gfx;
    const double t = std::max (1.0, std::floor (sc + 0.25));
    g.set (c.r, c.g, c.b, a);
    g.rect (std::floor (gsx (x)), std::floor (gsy (y0)), t, std::ceil (gsy (y1)) - std::floor (gsy (y0)));
    g.a = 1;
}

void HexGui::disc (double cx, double cy, double r, Rgb top, Rgb bot, double a)
{
    Gfx& g = *gfx;
    const double X = gsx (cx), Y = gsy (cy), R = r * sc;
    const int py0 = (int) std::floor (Y - R - 1), py1 = (int) std::ceil (Y + R + 1);
    for (int py = py0; py <= py1; ++py)
    {
        const double yc = py + 0.5, dy = yc - Y;
        const int px0 = (int) std::floor (X - R - 1), px1 = (int) std::ceil (X + R + 1);
        const Rgb c = mixc (top, bot, clampd ((yc - (Y - R)) / (2 * R), 0, 1));
        g.set (c.r, c.g, c.b, 1);
        for (int px = px0; px <= px1; ++px)
        {
            const double dx = px + 0.5 - X;
            const double cov = clampd (R - std::sqrt (dx * dx + dy * dy) + 0.5, 0, 1);
            if (cov > 0) g.pixel (px, py, a * cov);
        }
    }
    g.a = 1;
}

void HexGui::line (double x0, double y0, double x1, double y1, double w, Rgb c, double a)
{
    Gfx& g = *gfx;
    g.set (c.r, c.g, c.b, a);
    bar (gsx (x0), gsy (y0), gsx (x1), gsy (y1), std::max (1.0, w * sc));
    g.a = 1;
}

// Background (cached per size / theme / state)


// Layout

void HexGui::setExpanded (bool e)
{
    if (e == expanded) return;
    expanded = e;
    themeOpen = false;
    dropdown = 0;
    host.requestSize (kW, designHeight());
}

void HexGui::layout()
{
    knobs.clear();
    sliders.clear();
    hits.clear();
    if (kFlow) layoutFlow();
    else layoutClassic();
}

void HexGui::layoutPanel (double dy, int first)
{
    if (panelTab < first) panelTab = first;
    if (lastAdvTab < first) lastAdvTab = first;
    if (panelTab < kEqTab)
    {
        const int nt = kEqTab - first;
        const double x0 = 22, x1 = 1040, gap = 8, w = (x1 - x0 - gap * (nt - 1)) / nt;
        for (int t = 0; t < nt; ++t) hits.push_back ({ x0 + t * (w + gap), 330 + dy, x0 + t * (w + gap) + w, 350 + dy, 400 + first + t });
        int n = 0;
        while (n < kMaxItems && kTabs[panelTab][n].k >= 0 && (panelTab != kSurTab || surroundView())) ++n;
        const double slotW = std::min ((x1 - x0) / std::max (1, n), 145.0), sx0 = (x0 + x1) / 2 - slotW * n / 2;
        const double bw = std::min (slotW - 14, 128.0) / 2;
        for (int i = 0; i < n; ++i)
        {
            const TabItem& it = kTabs[panelTab][i];
            const double cx = sx0 + slotW * (i + 0.5);
            switch (it.kind)
            {
                case kKnob: knobs.push_back ({ it.k, cx, 422 + dy, 27, 4, 375 + dy, 460 + dy, knobLabel (it.k), fLabel }); break;
                case kChoice: hits.push_back ({ cx - bw, 410 + dy, cx + bw, 434 + dy, 7000 + it.k }); break;
                case kToggle: hits.push_back ({ cx - 36, 410 + dy, cx + 36, 434 + dy, 200 + it.k }); break;
                case kOption: hits.push_back ({ cx - 36, 410 + dy, cx + 36, 434 + dy, 6200 + it.k }); break;
                case kKeepMenu: hits.push_back ({ cx - bw, 410 + dy, cx + bw, 434 + dy, 6300 }); break;
                default: break;
            }
        }
    }
    else if (kFlow) layoutEqFlow();
    else layoutEqClassic (dy);
}

void HexGui::layoutDropdown()
{
    const double H = designHeight();
    if (dropdown == 1)
    {
        int rows = 0;
        for (int st = 0; st < std::max (1, bank.numSets); ++st)
        {
            int n = 0;
            for (int c = 1; c < bank.numCats; ++c) if (! bank.catSet || bank.catSet[c] == st) ++n;
            rows = std::max (rows, n + (bank.numSets > 1 ? 1 : 0));
        }
        ddX0 = 400; ddY0 = 62; ddX1 = 400 + 110 * std::max (1, bank.numSets); ddY1 = ddY0 + rows * 20 + 8;
        if (ddX1 > 1047) { ddX0 -= ddX1 - 1047; ddX1 = 1047; }
        for (int st = 0; st < std::max (1, bank.numSets); ++st)
        {
            double y = ddY0 + 4 + (bank.numSets > 1 ? 20 : 0);
            const double x0 = ddX0 + 4 + 110 * st;
            for (int c = 1; c < bank.numCats; ++c)
                if (! bank.catSet || bank.catSet[c] == st) { hits.push_back ({ x0, y, x0 + 102, y + 20, 3000 + st * 64 + c }); y += 20; }
        }
    }
    else if (dropdown == 2)
    {
        ddX0 = 14; ddY0 = 62; ddX1 = 1047; ddY1 = H - 8;
        ddRows = std::max (1, (int) ((ddY1 - ddY0 - 26) / 18));
        ddCols = 5;
        const int colsTotal = (nfl + ddRows - 1) / ddRows;
        ddScroll = std::max (0, std::min (ddScroll, std::max (0, colsTotal - ddCols)));
        for (int c = 0; c < ddCols; ++c)
            for (int r = 0; r < ddRows; ++r)
            {
                const int i = (ddScroll + c) * ddRows + r;
                if (i >= nfl) break;
                const double x0 = ddX0 + 6 + c * 206.0, y0 = ddY0 + 6 + r * 18;
                hits.push_back ({ x0, y0, x0 + 200, y0 + 17, 10000 + fl[i] });
            }
    }
}

// Presets

void HexGui::realCats()
{
    visibleCats();
    if (nvc > 0 && vc[0] == 0) { for (int i = 1; i < nvc; ++i) vc[i - 1] = vc[i]; --nvc; }
}

void HexGui::syncCategory()
{
    const int p = std::max (0, std::min (bank.numPrograms - 1, prog));
    set = setOf (p);
    realCats();
    cat = bank.programs[p].cat;
    filter();
}

void HexGui::openCategoryMenu()
{
    std::vector<MenuItem> items;
    for (int st = 0; st < std::max (1, bank.numSets); ++st)
    {
        if (bank.numSets > 1) items.push_back ({ bank.setNames[st], 0, false, true, st > 0 });
        for (int c = 1; c < bank.numCats; ++c)
            if (! bank.catSet || bank.catSet[c] == st) items.push_back ({ bank.cats[c], 1 + st * 64 + c, st == set && c == cat, false });
    }
    const bool native = host.hasNativeMenus() && popup (items, gsx (kFlow ? 396 + kPbx : 400), gsy (kFlow ? 50 : 139), (kFlow ? 360 : 260) * sc, 0, [this] (int id) {
        if (id <= 0) return;
        set = (id - 1) / 64; realCats();
        cat = (id - 1) % 64; filter();
        if (nfl > 0) load (fl[0]);
    });
    if (! native) dropdown = 1;
}

void HexGui::openPresetMenu()
{
    std::vector<MenuItem> items;
    for (int i = 0; i < nfl; ++i) items.push_back ({ bank.programs[fl[i]].name, 1 + fl[i], fl[i] == prog, false });
    popup (items, gsx (kFlow ? 396 + kPbx : 400), gsy (kFlow ? 50 : 199), (kFlow ? 360 : 260) * sc, 0, [this] (int id) { if (id > 0) load (id - 1); });
}

bool HexGui::popup (const std::vector<MenuItem>& items, double x, double y, double w, double h, std::function<void (int)> done)
{
    menuUp = true;
    tipOn = false;
    const bool ok = host.showMenu (items, x, y, w, h, [this, done] (int id) { menuUp = false; if (done) done (id); });
    if (! ok) menuUp = false;
    return ok;
}

void HexGui::openThemeMenu()
{
    std::vector<MenuItem> items;
    for (int i = noAuto() ? 1 : 0; i < 7; ++i) items.push_back ({ kThemeNames[i], 1 + i, themeIndex == i, false });
    const bool native = host.hasNativeMenus() && popup (items, gsx (960), gsy (40), 85 * sc, 0, [this] (int id) {
        if (id <= 0) return;
        themeIndex = id - 1;
        host.themeChanged (themeIndex);
    });
    if (! native) themeOpen = ! themeOpen;
}

std::string HexGui::categoryLabel() const
{
    if (! kFlow) return bank.cats[cat];
    std::string s = bank.numSets > 1 ? std::string (bank.setNames[set]) + " \xc2\xb7 " : std::string();
    return s + bank.cats[cat];
}

void HexGui::stepCategory (int dir)
{
    int i = 0;
    for (int j = 0; j < nvc; ++j) if (vc[j] == cat) i = j;
    i += dir;
    if (i < 0 || i >= nvc)
    {
        if (bank.numSets > 1) { set = (set + bank.numSets + dir) % bank.numSets; realCats(); }
        i = dir > 0 ? 0 : nvc - 1;
    }
    cat = vc[std::max (0, std::min (nvc - 1, i))];
    filter();
    if (nfl > 0) load (fl[0]);
}

void HexGui::stepPreset (int dir)
{
    if (nfl <= 0) return;
    int i = -1;
    for (int j = 0; j < nfl; ++j) if (fl[j] == prog) i = j;
    i = i < 0 ? 0 : (i + dir + nfl) % nfl;
    load (fl[i]);
}

void HexGui::toggleParam (int k)
{
    host.beginEdit (k);
    host.setParam (k, get (k) >= 0.5f ? 0.0f : 1.0f);
    host.endEdit (k);
}

// Input

bool HexGui::update (const GuiInput& in)
{
    const double pmx = mx, pmy = my;
    now = in.now;
    mx = (in.mouseX - ox) / sc;
    my = in.mouseY / sc;
    md = in.left;
    const bool press = md && ! lmd, rel = ! md && lmd;
    lmd = md;
    bool changed = press || rel || (mx != pmx || my != pmy);
    if (prog != lprog)
    {
        lprog = prog;
        syncCategory();
        changed = true;
    }
    if (! gfx) return changed;
    layout();
    if (dropdown) { hits.clear(); knobs.clear(); sliders.clear(); layoutDropdown(); }
    if (setupOpen) { hits.clear(); knobs.clear(); sliders.clear(); layoutSetup(); }
    if (setupOpen || setupBusy())
    {
        const auto st = host.setupState();
        const int key = st.phase * 100000 + st.done + (int) st.message.size() * 7 + (int) st.found.size() * 13
                        + st.levelsCount * 31 + (st.installed ? 10000000 : 0);
        if (key != setupKey) { setupKey = key; changed = true; }
    }

    if (dragType != 0)
    {
        if (md)
        {
            double v = dragV;
            if (dragType == 1) v = dragV + (dragY - in.mouseY) * (in.ctrl ? 0.0005 : 0.005) / sc;
            else
                for (const SliderDef& s : sliders)
                    if (s.k == dragK) v = dragV + (in.mouseX - dragX) / ((s.x1 - s.x0) * sc) * (in.ctrl ? 0.1 : 1.0);
            v = clampd (v, 0, 1);
            if ((float) v != get (dragK)) { host.setParam (dragK, (float) v); changed = true; }
        }
        else
        {
            host.endEdit (dragK);
            if (dragType == 1) host.setCursorHidden (false);
            dragType = 0;
            dragK = -1;
            changed = true;
        }
        return changed;
    }

    int nh = -1;
    if (themeOpen)
        for (int i = noAuto() ? 1 : 0, r = 0; i < 7; ++i, ++r) if (mx >= 960 && mx < 1045 && my >= 42 + r * 22 && my < 64 + r * 22) nh = 910 + i;
    if (nh < 0)
    {
        for (const KnobDef& d : knobs) if ((mx - d.x) * (mx - d.x) + (my - d.y) * (my - d.y) <= (d.r + 3) * (d.r + 3)) nh = d.k;
        for (const SliderDef& s : sliders) if (mx >= s.x0 - 8 && mx <= s.x1 + 8 && my >= s.y - 9 && my <= s.y + 9) nh = 100 + s.k;
        for (const Hit& h : hits) if (mx >= h.x0 && mx < h.x1 && my >= h.y0 && my < h.y1) nh = h.id;
    }
    if (nh != hot) { hot = nh; changed = true; }
    rawX = in.mouseX; rawY = in.mouseY;
    {
        const int nt = (dropdown || themeOpen || setupOpen) ? -1 : hot;
        if (nt != tipLast || md || in.wheel != 0) { tipLast = nt; tipT0 = now; }
        tipId = nt;
        const bool show = tipId >= 0 && ! md && ! menuUp && now - tipT0 >= 0.6 && ! tipFor (tipId).empty();
        if (show != tipOn) changed = true;
        tipOn = show;
    }

    if (in.right && ! setupOpen && hot == 901 && bank.captures)
    {
        setupOpen = true;
        return true;
    }

    if (press)
    {
        const bool dbl = hot == lastPressId && now - lastPress < 0.35;
        lastPress = now; lastPressId = hot;
        if (setupOpen)
        {
            if (hot == 950) setupOpen = false;
            else if (hot == 951) host.setupAction (SetupAction::kOpenPage);
            else if (hot == 952) host.setupAction (SetupAction::kChooseArchive);
            else if (hot == 953) host.setupAction (SetupAction::kInstallFound);
            else if (hot == 954) host.setupAction (SetupAction::kChooseFolder);
            else if (hot == 955) host.setupAction (SetupAction::kCancel);
            else if (hot == 956) host.setupAction (SetupAction::kOpenKnowledgeBase);
            else if (! (mx >= kSetupX0 && mx < kSetupX1 && my >= kSetupY0 && my < kSetupY1)) setupOpen = false;
            return true;
        }
        if (dropdown)
        {
            if (hot >= 10000) load (hot - 10000);
            else if (hot >= 3000 && hot < 4000)
            {
                set = (hot - 3000) / 64; realCats();
                cat = (hot - 3000) % 64; filter();
                if (nfl > 0) load (fl[0]);
            }
            if (! (mx >= ddX0 && mx < ddX1 && my >= ddY0 && my < ddY1) || hot >= 3000) dropdown = 0;
            return true;
        }
        if (themeOpen && hot < 910) themeOpen = false;
        if (hot >= 0 && hot < 100)
        {
            if (dbl) { host.beginEdit (hot); host.setParam (hot, defaultOf (hot)); host.endEdit (hot); }
            else { dragType = 1; dragK = hot; dragY = in.mouseY; dragV = get (hot); host.beginEdit (hot); host.setCursorHidden (true); }
        }
        else if (hot >= 100 && hot < 200)
        {
            const int k = hot - 100;
            if (dbl) { host.beginEdit (k); host.setParam (k, defaultOf (k)); host.endEdit (k); }
            else
                for (const SliderDef& s : sliders)
                    if (s.k == k)
                    {
                        host.beginEdit (k);
                        const double v = clampd ((mx - s.x0) / (s.x1 - s.x0), 0, 1);
                        host.setParam (k, (float) v);
                        dragType = 2; dragK = k; dragX = in.mouseX; dragV = v;
                    }
        }
        else if (hot >= 200 && hot < 300) toggleParam (hot - 200);
        else if (hot >= 700 && hot < 900)
        {
            const int k = (hot - 700) / 2, v = (hot - 700) % 2;
            host.beginEdit (k); host.setParam (k, v == 0 ? 1.0f : 0.0f); host.endEdit (k);
        }
        else if (hot == 330) setExpanded (! expanded);
        else if (hot == 331) { panelTab = kEqTab; setExpanded (true); }
        else if (hot == 332) { panelTab = lastAdvTab; setExpanded (true); }
        else if (hot == 310 || hot == 311) stepCategory (hot == 310 ? -1 : 1);
        else if (hot == 313 || hot == 314) stepPreset (hot == 313 ? -1 : 1);
        else if (hot == 312) openCategoryMenu();
        else if (hot == 315 && host.hasNativeMenus()) openPresetMenu();
        else if (hot == 315) { dropdown = 2; ddScroll = 0; int i = 0; for (int j = 0; j < nfl; ++j) if (fl[j] == prog) i = j; ddRows = std::max (1, (int) ((designHeight() - 96) / 18)); ddScroll = std::max (0, i / ddRows - 2); }
        else if (hot >= 400 && hot < 400 + kEqTab) { panelTab = hot - 400; lastAdvTab = panelTab; }
        else if (hot == 416) panelTab = kEqTab;
        else if (hot == 417) panelTab = lastAdvTab;
        else if (hot == 900) openThemeMenu();
        else if (hot == 901 && bank.captures) host.libraryToggled();
        else if (hot == 901) setupOpen = true;
        else if (hot >= 910 && hot < 917) { themeIndex = hot - 910; host.themeChanged (themeIndex); themeOpen = false; }
        else if (hot == 920) { lock = ! lock; host.lockChanged (lock); }
        else if (hot == 6100) openOptionsMenu();
        else if (hot >= 6200 && hot < 6300) host.setOption (hot - 6200, ! host.option (hot - 6200));
        else if (hot == 6300) openKeepMenu();
        else if (hot == 6000) openMeterMenu();
        else if (hot >= 7000 && hot < 7100) openChoiceMenu (hot - 7000);
        changed = true;
    }
    if (in.wheel != 0)
    {
        if (dropdown == 2) ddScroll = std::max (0, ddScroll - (in.wheel > 0 ? 1 : -1));
        else if (hot >= 0 && hot < 200)
        {
            const int k = hot % 100;
            host.beginEdit (k);
            host.setParam (k, (float) clampd (get (k) + (in.wheel > 0 ? 1 : -1) * (in.ctrl ? 0.001 : 0.01), 0, 1));
            host.endEdit (k);
        }
        changed = true;
    }
    return changed;
}

// Controls

void HexGui::drawKnob (const KnobDef& d, bool hov, bool inPanel, double alpha)
{
    kx[d.k] = d.x; ky[d.k] = d.y; kc[d.k] = knobCentre (d.k);
    krad = d.r;
    const double v = clampd (get (d.k), 0, 1), c = knobCentre (d.k);
    const double X = gsx (d.x), Y = gsy (d.y), R = d.r * sc, ring = d.ring * sc;
    const double body = d.r - d.ring - (d.r > 40 ? 3 : 2.5);
    ann (X, Y, R - ring, R, -kArc, kArc, inPanel ? pal.trackPanel : pal.track, alpha);
    const double av = -kArc + 2 * kArc * v, ac0 = -kArc + 2 * kArc * c;
    if (std::abs (av - ac0) > 1e-4) ann (X, Y, R - ring, R, std::min (av, ac0), std::max (av, ac0), th.ac, alpha * (hov ? 1 : 0.94));
    disc (d.x, d.y + body * 0.08, body + 1.5, { 0, 0, 0 }, { 0, 0, 0 }, 0.28 * alpha);
    disc (d.x, d.y, body, pal.bodyTop, pal.bodyBot, alpha);
    ann (X, Y, std::max (0.0, body * sc - std::max (1.0, sc)), body * sc, -kPi, kPi, pal.bezel, 0.55 * alpha);
    ann (X, Y, std::max (0.0, body * sc - 2 * sc), body * sc - std::max (1.0, sc), -1.1, 1.1, { 1, 1, 1 }, 0.05 * alpha);
    const double pr0 = body * 0.7, pr1 = body * 0.87, pw = clampd (body * 0.075, 2.4, 3.8);
    line (d.x + std::sin (av) * pr0, d.y - std::cos (av) * pr0, d.x + std::sin (av) * pr1, d.y - std::cos (av) * pr1, pw, pal.pointer, alpha);
    text (d.x, d.labelY, d.label, d.labelFont, pal.label, alpha, 1);
    text (d.x, d.valueY, valueText (d.k, v), fValue, th.ac, alpha, 1);
}

void HexGui::drawSlider (const SliderDef& s, bool hov)
{
    const double v = clampd (get (s.k), 0, 1), c = knobCentre (s.k);
    const std::string val = valueText (s.k, v);
    if (s.twoSided)
    {
        const double mid = (s.x0 + s.x1) / 2;
        text (mid, s.y - 19, s.label, fCaps, pal.label, 1, 1);
        if (v <= 0.5) text (s.x0 - 2, s.y - 19, val, fValue, th.ac, 1, 0);
        if (v >= 0.5) text (s.x1 + 5, s.y - 19, val, fValue, th.ac, 1, 2);
    }
    else
    {
        text (s.x0 + 3, s.y - 19, s.label, fCaps, pal.label, 1, 0);
        text (s.x1 + 3, s.y - 19, val, fValue, th.ac, 1, 2);
    }
    roundRect (s.x0, s.y - 2, s.x1, s.y + 2, 2, pal.sliderTrack, 1);
    const double xa = s.x0 + (s.x1 - s.x0) * std::min (v, c), xb = s.x0 + (s.x1 - s.x0) * std::max (v, c);
    if (xb - xa > 0.5) roundRect (xa, s.y - 2, xb, s.y + 2, 2, mulc (th.ac, 0.9), 1);
    const double tx = s.x0 + (s.x1 - s.x0) * v;
    disc (tx, s.y + 1, 7, { 0, 0, 0 }, { 0, 0, 0 }, 0.3);
    disc (tx, s.y, hov ? 6.8 : 6.2, mixc (th.ac, { 1, 1, 1 }, 0.08), mulc (th.ac, 0.92), 1);
}

void HexGui::drawButton (double x0, double y0, double x1, double y1, const char* label, bool on, bool hov)
{
    roundRect (x0, y0, x1, y1, (y1 - y0) / 2, on ? th.ac : (hov ? pal.pillSel : pal.pill), 1);
    text ((x0 + x1) / 2, (y0 + y1) / 2, label, fPill, on ? th.dk : th.t2, 1, 1);
}

void HexGui::drawPower (double cx, double cy, double r, bool on, bool hov)
{
    const Rgb c = on ? th.ac : th.t3;
    const double a = on ? 1 : (hov ? 1 : 0.8);
    const double lw = std::max (1.0, 1.35 * sc);
    ann (gsx (cx), gsy (cy), r * sc - lw, r * sc, 0.62, kPi, c, a);
    ann (gsx (cx), gsy (cy), r * sc - lw, r * sc, -kPi, -0.62, c, a);
    line (cx, cy - r - 0.4, cx, cy - r * 0.25, lw / sc, c, a);
}

void HexGui::drawChevron (double cx, double cy, int dir, Rgb c, double a, double size)
{
    const double w = size * 0.55, h = size;
    line (cx - dir * w * 0.5, cy - h * 0.5, cx + dir * w * 0.5, cy, 2.0, c, a);
    line (cx + dir * w * 0.5, cy, cx - dir * w * 0.5, cy + h * 0.5, 2.0, c, a);
}

void HexGui::drawShapeIcon (double cx, double cy, int kind, bool on, bool hov)
{
    const Rgb c = on ? th.ac : th.t3;
    const double a = on ? 1 : (hov ? 0.95 : 0.7), lw = 1.6;
    auto curve = [&] (auto fn, bool dotted) {
        const int n = 24;
        for (int i = 0; i < n; ++i)
        {
            if (dotted && (i % 2)) continue;
            const double u0 = i / (double) n, u1 = (i + 1) / (double) n;
            line (cx - 14 + 28 * u0, cy + fn (u0), cx - 14 + 28 * u1, cy + fn (u1), dotted ? 1.2 : lw, c, a * (dotted ? 0.8 : 1));
        }
    };
    if (kind == 0 || kind == 1)
    {
        const double sgn = kind == 0 ? 1 : -1;
        auto shelf = [sgn] (double u) { const double s = sstep ((u - 0.3) / 0.4); return kind0 (sgn, s, -3.5); };
        auto alt = [sgn] (double u) { const double s = sstep ((u - 0.3) / 0.4); return kind0 (sgn, s, 4.5); };
        curve (shelf, false);
        curve (alt, true);
    }
    else
    {
        curve ([] (double u) { const double t = (u - 0.5) / 0.22; return 3.5 - 8.5 * std::exp (-t * t); }, false);
        curve ([] (double u) { const double t = (u - 0.5) / 0.22; return 3.5 + 3.5 * std::exp (-t * t); }, true);
    }
}

void HexGui::drawEqIcon (double cx, double cy, Rgb c, double a)
{
    const int n = 20;
    for (int i = 0; i < n; ++i)
    {
        const double u0 = i / (double) n, u1 = (i + 1) / (double) n;
        auto f = [] (double u) { const double t = (u - 0.5) / 0.2; return 3 - 7 * std::exp (-t * t); };
        line (cx - 10 + 20 * u0, cy + f (u0), cx - 10 + 20 * u1, cy + f (u1), 1.2, c, a);
        if (i % 2 == 0)
        {
            auto gdn = [] (double u) { const double t = (u - 0.5) / 0.2; return 3 + 4 * std::exp (-t * t); };
            line (cx - 10 + 20 * u0, cy + gdn (u0), cx - 10 + 20 * u1, cy + gdn (u1), 1.0, c, a * 0.8);
        }
    }
}

void HexGui::drawKnobIcon (double cx, double cy, Rgb c, double a)
{
    const double lw = std::max (1.0, 1.2 * sc);
    ann (gsx (cx), gsy (cy), 7 * sc - lw, 7 * sc, -kPi, kPi, c, a);
    line (cx, cy - 6.2, cx, cy - 2.5, 1.3, c, a);
}


void HexGui::glowText (double x, double y, const std::string& s, int font, Rgb c, double a, int align)
{
    const double d1 = 1.0 / sc, d2 = 2.0 / sc;
    for (int i = 0; i < 8; ++i)
    {
        const double ang = i * kPi / 4;
        text (x + d2 * std::cos (ang), y + d2 * std::sin (ang), s, font, c, a * 0.07, align);
        text (x + d1 * std::cos (ang), y + d1 * std::sin (ang), s, font, c, a * 0.14, align);
    }
    text (x, y, s, font, mixc (c, { 1, 1, 1 }, 0.06), a, align);
}



void HexGui::drawPanelBody (double dy)
{
    if (panelTab != kEqTab)
    {
        for (const Hit& h : hits)
            if (h.id >= 400 && h.id < 400 + kEqTab)
            {
                const bool sel = h.id - 400 == panelTab, idleTab = h.id - 400 == kSurTab && ! surroundView();
                roundRect (h.x0, h.y0, h.x1, h.y1, 3, sel ? pal.pillSel : (hot == h.id ? mulc (pal.pill, 1.15) : pal.pill), 1);
                text ((h.x0 + h.x1) / 2, (h.y0 + h.y1) / 2, kTabNames[h.id - 400], fPill,
                      idleTab ? pal.dim : sel ? th.ac : (hot == h.id ? th.t2 : pal.dim), idleTab ? (sel ? 0.9 : 0.5) : 1, 1);
            }
        if (panelTab == kSurTab && ! surroundView())
        {
            text (531, 398 + dy, "Surround controls are inactive on a stereo track", fLabel, pal.label, 1, 1);
            text (531, 424 + dy, "Set the track to more than two channels to use them", fTick, pal.dim, 1, 1);
        }
        for (const Hit& h : hits)
        {
            if (h.y0 < 400 + dy) continue;
            const double cx = (h.x0 + h.x1) / 2;
            std::string label, value;
            bool on = false;
            if (h.id >= 7000 && h.id < 7100)
            {
                label = knobLabel (h.id - 7000);
                value = upper (host.valueText (h.id - 7000, get (h.id - 7000)));
            }
            else if (h.id >= 200 && h.id < 300)
            {
                label = knobLabel (h.id - 200);
                on = get (h.id - 200) >= 0.5f;
                value = on ? "ON" : "OFF";
            }
            else if (h.id >= 6200 && h.id < 6300)
            {
                label = optionLabel (h.id - 6200);
                on = host.option (h.id - 6200);
                value = on ? "ON" : "OFF";
            }
            else if (h.id == 6300)
            {
                int n = 0;
                for (int g = 0; g < kNumKeep; ++g) n += host.option (GuiOptions::kKeep0 + g) ? 1 : 0;
                label = "Keep On Preset";
                value = n == 0 ? std::string ("NOTHING") : n == kNumKeep ? std::string ("EVERYTHING") : std::to_string (n) + (n == 1 ? " GROUP" : " GROUPS");
            }
            else continue;
            text (cx, 375 + dy, label, fLabel, pal.label, 1, 1);
            drawButton (h.x0, h.y0, h.x1, h.y1, value.c_str(), on, hot == h.id);
        }
        return;
    }
    if (kFlow) drawEqFlow();
    else drawEqClassic (dy);
}

void HexGui::drawDropdown()
{
    roundRect (ddX0, ddY0, ddX1, ddY1, 6, mulc (th.pn, 1.05), 0.98);
    if (dropdown == 1 && bank.numSets > 1)
        for (int st = 0; st < bank.numSets; ++st) text (ddX0 + 12 + 110 * st, ddY0 + 14, bank.setNames[st], fCaps, th.ac, 1, 0);
    for (const Hit& h : hits)
    {
        if (h.id >= 10000)
        {
            const int p = h.id - 10000;
            if (p == prog) roundRect (h.x0, h.y0, h.x1, h.y1, 3, th.ac, 0.9);
            else if (hot == h.id) roundRect (h.x0, h.y0, h.x1, h.y1, 3, th.hv, 0.9);
            text (h.x0 + 8, (h.y0 + h.y1) / 2, bank.programs[p].name, fUi, p == prog ? th.dk : th.t1, 1, 0);
        }
        else if (h.id >= 3000 && h.id < 4000)
        {
            const int st = (h.id - 3000) / 64, c = (h.id - 3000) % 64;
            const bool sel = st == set && c == cat;
            if (sel) roundRect (h.x0, h.y0, h.x1, h.y1, 3, th.ac, 0.9);
            else if (hot == h.id) roundRect (h.x0, h.y0, h.x1, h.y1, 3, th.hv, 0.9);
            text (h.x0 + 8, (h.y0 + h.y1) / 2, bank.cats[c], fUi, sel ? th.dk : th.t1, 1, 0);
        }
    }
}

void HexGui::draw (Gfx& g, int width, int height)
{
    gfx = &g;
    if (g.width() != width || g.height() != height) g.resize (width, height);
    sc = std::max (0.45, width / (double) kW);
    ox = 0;
    const int key = (int) std::lround (sc * 10000);
    if (key != fontScaleKey)
    {
        fontScaleKey = key;
        g.setFontFace (fKnobBig, 18.5 * sc, 3);
        g.setFontFace (fLabel, 18 * sc, 2);
        g.setFontFace (fValue, 16 * sc, 2);
        g.setFontFace (fCaps, 14 * sc, 3);
        g.setFontFace (fTick, 13 * sc, 2);
        g.setFontFace (fPill, 15 * sc, 3);
        g.setFontFace (fLcd, 24.5 * sc, 5);
        g.setFontFace (fLcdSmall, 20.5 * sc, 5);
        g.setFontFace (fLcdTiny, 17.5 * sc, 5);
        g.setFontFace (fBig, 21.5 * sc, 3);
        g.setFontFace (fSmall, 12.5 * sc, 3);
        g.setFontFace (fUi, 14.5 * sc, 2);
        g.setFontFace (fTab, 17 * sc, 2);
    }
    const int t = effectiveTheme();
    if (t != thl) { applyTheme (t); thl = t; makePalette(); }
    if (prog != lprog || cat == 0) { syncCategory(); lprog = prog; }
    layout();
    if (kFlow) drawFlow(); else drawClassic (width, height);
    if (themeOpen)
    {
        const int t0 = noAuto() ? 1 : 0;
        roundRect (960, 42, 1045, 42 + (7 - t0) * 22, 6, mulc (th.pn, 1.05), 0.98);
        for (int i = t0; i < 7; ++i)
        {
            const int r = i - t0;
            if (hot == 910 + i || themeIndex == i) roundRect (962, 43 + r * 22, 1043, 63 + r * 22, 4, themeIndex == i ? th.ac : th.hv, 0.9);
            text (972, 53 + r * 22, kThemeNames[i], fUi, themeIndex == i ? th.dk : th.t1, 1, 0);
        }
    }
    if (setupOpen)
    {
        hits.clear();
        layoutSetup();
        drawSetup();
    }
    else if (dropdown)
    {
        hits.clear();
        layoutDropdown();
        drawDropdown();
    }
    else if (! themeOpen) drawHexTip();
}


std::string HexGui::tipFor (int id) const
{
    const int k = id >= 0 && id < 100 ? id : (id >= 100 && id < 200 ? id - 100 : (id >= 7000 && id < 7100 ? id - 7000 : (id >= 200 && id < 300 && id != 247 ? id - 200 : -1)));
    if (id == 6000) return "Meter view: input or output levels per speaker row, or the wet trim, delay and width of each row";
    if (k >= GuiSurround::kTrim0 && k < GuiSurround::kWidth0 + GuiSurround::kNumRows)
    {
        const int r = (k - GuiSurround::kTrim0) % GuiSurround::kNumRows, v = (k - GuiSurround::kTrim0) / GuiSurround::kNumRows;
        static const char* const rn[6] = { "front", "centre", "wide", "side", "rear", "height" };
        return std::string (v == 0 ? "Wet Trim: reverb level of the " : v == 1 ? "Wet Delay: extra delay of the reverb in the " : "Wet Width: width of the reverb in the ")
               + rn[r] + " speakers";
    }
    switch (k)
    {
        case 0: return "Mix: balance between the dry signal and the reverb";
        case 1: return "Level: reverb level";
        case 2: return "Decay Time: rebuilds the recorded response to this reverb time (double-click: the recording's own time)";
        case 3: return "Low Freq: crossover of the low decay band";
        case 4: return "Low Mult: decay time of the low band relative to Decay Time";
        case 5: return "High Freq: crossover of the high decay band";
        case 6: return "High Mult: decay time of the high band relative to Decay Time";
        case 9: return "Width: stereo width of the reverb";
        case 10: return "Pre-delay: delay before the reverb";
        case 11: return "Low Shelf: frequency of the reverb's low shelf";
        case 12: return "Low Gain: gain of the reverb's low shelf";
        case 13: return "High Shelf: frequency of the reverb's high shelf";
        case 14: return "High Gain: gain of the reverb's high shelf";
        case 17: return "Gate: how hard quiet input closes the reverb";
        case 18: return "Gate Attack: how fast the gate opens";
        case 19: return "Gate Release: how fast the gate closes";
        case 20: return "Decay Mode: how a new Decay Time reshapes the response (Sabine is the most natural)";
        case 21: return "Smooth: evens out the grain of the tail";
        case 22: return "IR Offset: starts the response later (positive) or adds a gap before it (negative)";
        case 23: return "Pattern: early reflections from another program (Preset: this program's own)";
        case 24: return "Early Roll-off: high cut on the early reflections";
        case 25: return "Late Roll-off: high cut on the reverb tail";
        case 26: return "Echo Time: spacing of the echo voices";
        case 27: return "Echo Level: level of the echo voices (Off at the minimum)";
        case 28: return "Echo Sync: lock the echo time to the host tempo";
        case 29: return "Echo Note: note value of the synced echoes";
        case 34: return "Sidechain: duck from the sidechain input instead of the main input";
        case 35: return "Pre-delay Sync: lock the pre-delay to the host tempo";
        case 36: return "Pre-delay Note: note value of the synced pre-delay";
        case 37: return "Early / Late: cut the tail (left) or the early reflections (right); centre plays the recording as it is";
        case 38: return "Input: True Stereo, the program's Mono to Stereo capture, or No Crossfeed (each side to itself)";
        case 39: return "Output: level of the whole plug-in output";
        case 40: return "Early: level of the early reflections";
        case 41: return "Late: level of the reverb tail";
        case 42: return "VLF Level: level of the very-low-frequency reverb layer";
        case 43: return "VLF Time: decay time of the very-low-frequency layer";
        case 44: return "Duck: how far the reverb dips while the input is playing";
        case GuiSurround::kMode: return "Propagation: how the reverb of each speaker pair spreads into the others (surround tracks)";
        case GuiSurround::kXfeed: return "Crossfeed: level of the reverb sent between speaker pairs (surround tracks)";
        case GuiSurround::kXdelay: return "Crossfeed Delay: delay of the reverb sent between speaker pairs (surround tracks)";
        case GuiSurround::kToCentre: return "Feed Centre: the crossfeed also reaches the centre speaker (surround tracks)";
        case GuiSurround::kHardCentre: return "Mono To Centre: a mono source plays from the centre speaker, not a phantom centre in L / R";
        case GuiSurround::kFlip: return "Flip Side / Rear: swap the side and rear speaker pairs";
        case 81: return "Duck Mode: Late ducks the tail and VLF and leaves the early reflections; Wet ducks the whole reverb";
        case 45: return "Threshold: input level where ducking starts";
        case 46: return "Duck Release: how fast the reverb returns after the input stops";
        case 49: return "Lo Cut frequency";
        case 52: case 56: case 61: return "Band frequency";
        case 53: case 57: case 62: return "Band gain";
        case 54: case 58: case 63: return "Band width (Q)";
        case 65: return "Hi Cut frequency";
        case 69: return "Hall Model: set the decay from a hall's volume and absorption";
        case 70: return "Volume: size of the modelled hall";
        case 71: return "Absorption: average absorption of the hall's surfaces";
        case 72: return "Place Source: place the source at a distance from the listener";
        case 73: return "Distance: source to listener";
        case 74: return "Source Size: width of the source (Off: a point)";
        case 75: return "Mic Distance: spacing of the listening pair (Off: coincident)";
        case 76: return "Direct Highs: tone of the direct sound";
        case 77: return "Direct Air: air absorption on the direct sound";
        case 79: return "Direct Delay: delay of the direct sound";
        case 80: return "Reverb Gap: extra delay of the reverb after the direct sound";
        default: break;
    }
    switch (id)
    {
        case 6100: return "Options";
        case 6200 + GuiOptions::kLowCpu: return "Low CPU: convolve in large blocks without Weave, adding about 85 ms of latency";
        case 6200 + GuiOptions::kHalfRate: return "Half Rate: convolve at half the sample rate (less CPU, less top end)";
        case 6300: return "Keep On Preset: control groups that keep their settings when you change program (all instances)";
        case 247: return "Master EQ on / off";
        case 248: return "Lo Cut on / off"; case 250: return "Low band on / off"; case 255: return "Mid band on / off";
        case 259: return "High band on / off"; case 264: return "Hi Cut on / off";
        case 802: case 820: return "Shelf shape"; case 803: case 821: return "Bell shape";
        case 310: case 311: return "Previous / next category";
        case 312: return "Choose a category";
        case 313: case 314: return "Previous / next program";
        case 315: return "Choose a program";
        case 900: return "Colour theme";
        case 901: return ! bank.captures ? (setupBusy() ? "Unpacking the LiquidSonics captures"
                                                        : "Add the free LiquidSonics captures of the Bricasti M7: 221 more programs")
                       : bank.capturesOn ? "LiquidSonics captures: eight per program, Weave moves between them. Click for Samplicity, right-click for details"
                                         : "Samplicity impulse responses. Click for the LiquidSonics captures, right-click for details";
        case 920: return lock ? "Mix locked: program changes keep Mix, Level, Width and Output" : "Lock Mix: keep Mix, Level, Width and Output when changing program";
        default: return "";
    }
}

bool HexGui::setupBusy() const
{
    const int p = host.setupState().phase;
    return p == SetupState::kChecking || p == SetupState::kUnpacking;
}

// LiquidSonics setup

void HexGui::layoutSetup()
{
    const auto st = host.setupState();
    const bool busy = st.phase == SetupState::kChecking || st.phase == SetupState::kUnpacking;
    const bool done = st.phase == SetupState::kDone || st.installed;
    const double bx1 = kSetupX1 - 32, bx0 = bx1 - 160, tx = kSetupX0 + 72;
    hits.push_back ({ bx0, kSetupY0 + 112, bx1, kSetupY0 + 140, 951 });
    hits.push_back ({ tx, kSetupY0 + 130, kSetupX0 + 420, kSetupY0 + 146, 956 });
    if (! busy && ! done)
    {
        hits.push_back ({ bx0, kSetupY0 + 182, bx1, kSetupY0 + 210, st.found.empty() ? 952 : 953 });
        hits.push_back ({ tx, kSetupY0 + 238, kSetupX0 + 330, kSetupY0 + 258, 954 });
        if (! st.found.empty()) hits.push_back ({ kSetupX0 + 350, kSetupY0 + 238, kSetupX0 + 560, kSetupY0 + 258, 952 });
    }
    if (busy) hits.push_back ({ kSetupX1 - 232, kSetupY1 - 46, kSetupX1 - 132, kSetupY1 - 18, 955 });
    hits.push_back ({ kSetupX1 - 122, kSetupY1 - 46, kSetupX1 - 32, kSetupY1 - 18, 950 });
}

double HexGui::wrapText (double x, double y, double width, const std::string& s, int font, Rgb c, double lineH)
{
    Gfx& g = *gfx;
    g.useFont (font);
    std::string lineNow, word;
    auto fits = [&] (const std::string& t) { double tw, tht; g.measure (t, tw, tht); return tw / sc <= width; };
    auto flush = [&] { if (! lineNow.empty()) { text (x, y, lineNow, font, c, 1, 0); y += lineH; lineNow.clear(); } };
    for (size_t i = 0; i <= s.size(); ++i)
    {
        if (i == s.size() || s[i] == ' ')
        {
            const std::string next = lineNow.empty() ? word : lineNow + " " + word;
            if (! lineNow.empty() && ! fits (next)) { flush(); lineNow = word; }
            else lineNow = next;
            word.clear();
        }
        else word += s[i];
    }
    flush();
    return y;
}

void HexGui::drawSetup()
{
    const auto st = host.setupState();
    const bool busy = st.phase == SetupState::kChecking || st.phase == SetupState::kUnpacking;
    const bool justDone = st.phase == SetupState::kDone;
    const bool done = justDone || st.installed;
    fillRect (0, 0, kW, designHeight(), { 0, 0, 0 }, 0.55);
    roundRect (kSetupX0 - 1, kSetupY0 - 1, kSetupX1 + 1, kSetupY1 + 1, 11, th.pe, 1);
    roundRect (kSetupX0, kSetupY0, kSetupX1, kSetupY1, 10, mulc (th.pn, 1.05), 1);
    const double x = kSetupX0 + 32, tx = kSetupX0 + 72, bx1 = kSetupX1 - 32, bx0 = bx1 - 160;
    text (x, kSetupY0 + 34, "LIQUIDSONICS CAPTURES", fCaps, th.ac, 1, 0);
    text (x, kSetupY0 + 60, "Free captures of the Bricasti M7: 221 programs in the M7's own banks, eight captures each.", fUi, th.t1, 1, 0);
    text (x, kSetupY0 + 82, "Weave moves between each program's eight captures. They are not included with Skyloom 7.", fUi, th.t3, 1, 0);

    auto step = [&] (double y, const std::string& n, bool ticked, const std::string& title, const std::string& sub, Rgb subColour) {
        disc (x + 12, y, 12, ticked ? th.ac : mulc (th.pn, 1.6), ticked ? th.ac : mulc (th.pn, 1.6), 1);
        if (ticked)
        {
            line (x + 6.5, y + 0.5, x + 10.5, y + 4.5, 2, th.dk, 1);
            line (x + 10.5, y + 4.5, x + 17.5, y - 4, 2, th.dk, 1);
        }
        else text (x + 12, y, n, fSmall, th.t1, 1, 1);
        text (tx, y - 9, title, fValue, th.t1, 1, 0);
        text (tx, y + 12, sub, fSmall, subColour, 1, 0);
    };
    auto clip = [] (const std::string& s, size_t n) { return s.size() <= n ? s : "..." + s.substr (s.size() - n + 3); };
    step (kSetupY0 + 126, "1", done, "Download the archive from LiquidSonics (7z, about 2.6 GB)",
          "Link not working? Open the LiquidSonics Knowledge Base page instead.", hot == 956 ? th.t1 : th.ac);
    drawButton (bx0, kSetupY0 + 112, bx1, kSetupY0 + 140, "DOWNLOAD", false, hot == 951);

    step (kSetupY0 + 196, "2", done, "No need to unpack it: Skyloom 7 does that",
          st.installed && ! justDone ? "In use: " + clip (st.folder, 80)
          : justDone ? "Unpacked into Skyloom 7's own folder." : st.found.empty() ? "Drop the archive on this window, or choose it." : "Found: " + st.found, th.t3);
    if (! busy && ! done)
    {
        drawButton (bx0, kSetupY0 + 182, bx1, kSetupY0 + 210, st.found.empty() ? "CHOOSE ARCHIVE" : "ADD IT", ! st.found.empty(), hot == 952 || hot == 953);
        text (tx, kSetupY0 + 248, "Already unpacked? Choose the folder", fUi, hot == 954 ? th.t1 : th.ac, 1, 0);
        if (! st.found.empty()) text (kSetupX0 + 350, kSetupY0 + 248, "Another archive ...", fUi, hot == 952 ? th.t1 : th.ac, 1, 0);
    }

    const double sy = kSetupY0 + 252;
    if (st.phase == SetupState::kChecking) text (x, sy + 6, "Checking the archive ...", fUi, th.t1, 1, 0);
    else if (st.phase == SetupState::kUnpacking)
    {
        const double f = st.total > 0 ? (double) st.done / st.total : 0;
        roundRect (x, sy + 2, bx1, sy + 10, 4, mulc (th.pn, 1.6), 1);
        if (f > 0) roundRect (x, sy + 2, x + std::max (8.0, (bx1 - x) * f), sy + 10, 4, th.ac, 1);
        text (x, sy + 30, "Unpacking: " + std::to_string (st.done) + " of " + std::to_string (st.total) + " files", fUi, th.t1, 1, 0);
    }
    else if (st.phase == SetupState::kFailed) wrapText (x, sy + 30, bx1 - x, st.message, fUi, th.ac, 20);
    else if (justDone) wrapText (x, sy + 6, bx1 - x, st.message + " The pill above switches between the LiquidSonics captures and Samplicity. The downloaded archive is no longer needed.", fUi, th.t1, 20);
    else if (st.installed) text (x, sy + 6, "Click the pill above to switch between the LiquidSonics captures and Samplicity.", fUi, th.t3, 1, 0);

    {
        const double ly = kSetupY0 + kLevelsDy;
        line (x, ly - 50, bx1, ly - 50, 1, th.pe, 0.8);
        step (ly, "3", st.levelsCount > 0, "Head and tail at LiquidSonics' own levels" + (st.levelsCount > 0 ? ": " + std::to_string (st.levelsCount) + " programs" : std::string()),
              st.levelsCount > 0 ? "As LiquidSonics mixed them for their Bricasti M7 pack for VerbSuite Classics. Built into Skyloom 7."
                                 : "Nothing to do: Skyloom 7 knows each program's mix from LiquidSonics' VerbSuite Classics pack.", th.t3);
    }

    if (busy) drawButton (kSetupX1 - 232, kSetupY1 - 46, kSetupX1 - 132, kSetupY1 - 18, "CANCEL", false, hot == 955);
    drawButton (kSetupX1 - 122, kSetupY1 - 46, kSetupX1 - 32, kSetupY1 - 18, "CLOSE", justDone, hot == 950);
}

void HexGui::drawHexTip()
{
    if (! tipOn) return;
    const std::string s = tipFor (tipId);
    if (s.empty()) return;
    Gfx& g = *gfx;
    double tw, tht;
    g.useFont (fUi); g.measure (s, tw, tht);
    const double tpw = tw + std::floor (16 * sc), tph = tht + std::floor (10 * sc);
    double tpx = rawX + std::floor (14 * sc), tpy = rawY + std::floor (20 * sc);
    if (tpx + tpw > g.width() - 2) tpx = std::max (2.0, g.width() - 2 - tpw);
    if (tpy + tph > g.height() - 2) tpy = std::max (2.0, rawY - std::floor (8 * sc) - tph);
    frr (tpx + 2, tpy + 3, tpx + tpw + 2, tpy + tph + 3, std::floor (5 * sc), { 0, 0, 0 }, 0.35);
    frr (tpx, tpy, tpx + tpw, tpy + tph, std::floor (5 * sc), mulc (th.pn, 1.25), 0.98);
    bord (tpx, tpy, tpx + tpw, tpy + tph, std::floor (5 * sc), std::max (1.0, std::floor (sc + 0.5)), th.pe, 0.6);
    g.set (th.t1.r, th.t1.g, th.t1.b, 1);
    g.x = tpx + std::floor (8 * sc); g.y = tpy + std::floor (5 * sc);
    g.drawString (s);
}

// Signal-flow layout

namespace
{
constexpr double kCardX0[4] = { 801.75, 24, 283.25, 542.5 };
constexpr double kCardX1[4] = { 1037, 259.25, 518.5, 777.75 };
constexpr double kLockX = 704, kLockY = 266;
constexpr double kCardY0 = 78, kCardY1 = 438, kBarY0 = 456, kBarY1 = 500, kPanelDy = 189;
}

void HexGui::layoutFlow()
{
    if (panelTab < kFirstTab) panelTab = kFirstTab;
    if (lastAdvTab < kFirstTab) lastAdvTab = kFirstTab;
    const double ce = (kCardX0[1] + kCardX1[1]) / 2, cl = (kCardX0[2] + kCardX1[2]) / 2, co = (kCardX0[3] + kCardX1[3]) / 2;
    knobs.push_back ({ 2, cl, 196, 56, 7, 127, 266, "Decay Time", fKnobBig });
    knobs.push_back ({ 0, co, 196, 56, 7, 127, 266, "Mix", fKnobBig });
    knobs.push_back ({ 1, co - 56, 330, 24, 4, 290, 366, "Level", fLabel });
    knobs.push_back ({ 9, co + 56, 330, 24, 4, 290, 366, "Width", fLabel });
    knobs.push_back ({ 10, ce, 196, 56, 7, 127, 266, "Pre-delay", fKnobBig });
    knobs.push_back ({ 23, ce, 330, 24, 4, 290, 366, "Pattern", fLabel });
    knobs.push_back ({ 43, cl, 330, 24, 4, 290, 366, "VLF Time", fLabel });
    nFace = knobs.size();
    sliders.push_back ({ 37, kCardX0[1] + 18, kCardX1[1] - 18, 410, "EARLY / LATE", false });
    sliders.push_back ({ 42, kCardX0[2] + 18, kCardX1[2] - 18, 410, "VERY LOW FREQ", false });
    sliders.push_back ({ 39, kCardX0[3] + 18, kCardX1[3] - 18, 410, "OUTPUT", false });
    hits.push_back ({ 352 + kPbx, 10, 390 + kPbx, 50, 313 });
    hits.push_back ({ 762 + kPbx, 10, 800 + kPbx, 50, 314 });
    double cw = 120;
    if (gfx)
    {
        double tw, tht;
        gfx->useFont (fCaps);
        gfx->measure (categoryLabel(), tw, tht);
        cw = std::min (170.0, tw / sc);
    }
    hits.push_back ({ 396 + kPbx, 10, 396 + kPbx + cw + 28, 50, 312 });
    hits.push_back ({ 396 + kPbx + cw + 28, 10, 756 + kPbx, 50, 315 });
    hits.push_back ({ 960, 16, 1045, 40, 900 });
    if (bank.captures || bank.capturesOffer) hits.push_back ({ 838, 16, 946, 40, 901 });
    hits.push_back ({ kLockX - 11, kLockY - 12, kLockX + 11, kLockY + 12, 920 });
    const double by = (kBarY0 + kBarY1) / 2;
    hits.push_back ({ 515, by - 12, 545, by + 12, 330 });
    hits.push_back ({ 18, by - 12, 200, by + 12, expanded ? 417 : 332 });
    hits.push_back ({ 850, by - 12, 1026, by + 12, expanded ? 416 : 331 });
    hits.push_back ({ 1028, by - 12, 1050, by + 12, 247 });
    layoutSurround();
    if (expanded) layoutPanel (kPanelDy, kFirstTab);
}

void HexGui::openChoiceMenu (int k)
{
    const auto names = host.choiceNames (k);
    if (names.size() < 2) return;
    const int n = (int) names.size(), cur = (int) std::lround (get (k) * (n - 1));
    if (! host.hasNativeMenus()) { host.beginEdit (k); host.setParam (k, (float) ((cur + 1) % n) / (float) (n - 1)); host.endEdit (k); return; }
    std::vector<MenuItem> items;
    items.push_back ({ knobLabel (k), 0, false, true });
    for (int i = 0; i < n; ++i) items.push_back ({ names[(size_t) i], 1 + i, i == cur, false });
    double x0 = 0, y1 = 0, w = 0;
    for (const Hit& h : hits) if (h.id == 7000 + k) { x0 = h.x0; y1 = h.y1; w = h.x1 - h.x0; }
    popup (items, gsx (x0), gsy (y1), std::max (w, 180.0) * sc, 0, [this, k, n] (int id) {
        if (id <= 0) return;
        host.beginEdit (k); host.setParam (k, (float) (id - 1) / (float) (n - 1)); host.endEdit (k);
    });
}

void HexGui::openKeepMenu()
{
    if (! host.hasNativeMenus()) return;
    std::vector<MenuItem> items;
    items.push_back ({ "Keep On Program Change (all instances)", 0, false, true });
    for (int g = 0; g < kNumKeep; ++g) items.push_back ({ kKeepNames[g], 1 + g, host.option (GuiOptions::kKeep0 + g), false });
    double x0 = 0, y1 = 0, w = 0;
    for (const Hit& h : hits) if (h.id == 6300) { x0 = h.x0; y1 = h.y1; w = h.x1 - h.x0; }
    popup (items, gsx (x0), gsy (y1), std::max (w, 220.0) * sc, 0, [this] (int id) {
        if (id > 0) host.setOption (GuiOptions::kKeep0 + id - 1, ! host.option (GuiOptions::kKeep0 + id - 1));
    });
}



namespace
{
struct EqBand { const char* name; int on; int shapeK; int knobs[3]; const char* labels[3]; int n; };
const EqBand kEqBands[5] = {
    { "LO CUT", 48, -1, { 49, -1, -1 }, { "Frequency", "", "" }, 1 },
    { "LOW", 50, 51, { 53, 52, 54 }, { "Gain", "Frequency", "Q" }, 3 },
    { "MID", 55, -1, { 57, 56, 58 }, { "Gain", "Frequency", "Q" }, 3 },
    { "HIGH", 59, 60, { 62, 61, 63 }, { "Gain", "Frequency", "Q" }, 3 },
    { "HI CUT", 64, -1, { 65, -1, -1 }, { "Frequency", "", "" }, 1 } };
constexpr double kEqY0 = 514, kEqY1 = 656, kEqHy = 531;

void eqBandX (int b, double& x0, double& x1)
{
    const double gap = 10, total = 1040 - 22 - 4 * gap, unit = total / 11.8;
    double x = 22;
    for (int i = 0; i < 5; ++i)
    {
        const double w = (kEqBands[i].n == 1 ? 1.4 : 3.0) * unit;
        if (i == b) { x0 = x; x1 = x + w; return; }
        x += w + gap;
    }
}
}

void HexGui::layoutEqFlow()
{
    for (int b = 0; b < 5; ++b)
    {
        const EqBand& e = kEqBands[b];
        double x0, x1;
        eqBandX (b, x0, x1);
        const double slot = (x1 - x0) / e.n;
        for (int i = 0; i < e.n; ++i)
            knobs.push_back ({ e.knobs[i], x0 + slot * (i + 0.5), 598, 24, 4, 559, 637, e.labels[i], fLabel });
        hits.push_back ({ x1 - 48, kEqHy - 9, x1 - 10, kEqHy + 9, 200 + e.on });
        if (e.shapeK >= 0)
        {
            const double sx1 = x1 - 56, sx0 = sx1 - 60;
            const int base = 700 + 2 * e.shapeK;
            hits.push_back ({ sx0, kEqHy - 9, sx0 + 30, kEqHy + 9, base });
            hits.push_back ({ sx0 + 30, kEqHy - 9, sx1, kEqHy + 9, base + 1 });
        }
    }
}

void HexGui::drawEqShape (double cx, double cy, int kind, Rgb c)
{
    const double w = 9, h = 4;
    if (kind == 2)
    {
        line (cx - w, cy + h, cx - 3.5, cy + h, 1.6, c, 1);
        line (cx - 3.5, cy + h, cx, cy - h, 1.6, c, 1);
        line (cx, cy - h, cx + 3.5, cy + h, 1.6, c, 1);
        line (cx + 3.5, cy + h, cx + w, cy + h, 1.6, c, 1);
        return;
    }
    const double s = kind == 0 ? -1 : 1;
    line (cx - w, cy - s * h, cx - 2.5, cy - s * h, 1.6, c, 1);
    line (cx - 2.5, cy - s * h, cx + 2.5, cy + s * h, 1.6, c, 1);
    line (cx + 2.5, cy + s * h, cx + w, cy + s * h, 1.6, c, 1);
}

void HexGui::drawEqFlow()
{
    const bool master = get (47) >= 0.5f;
    const Rgb card = mixc (pal.panel, { 0, 0, 0 }, 0.28), edge = mixc (card, th.ac, 0.12);
    for (int b = 0; b < 5; ++b)
    {
        const EqBand& e = kEqBands[b];
        double x0, x1;
        eqBandX (b, x0, x1);
        roundRect (x0, kEqY0, x1, kEqY1, 10, edge, 1);
        roundRect (x0 + 1, kEqY0 + 1, x1 - 1, kEqY1 - 1, 9, card, 1);
        const bool on = get (e.on) >= 0.5f;
        text (x0 + 14, kEqHy, e.name, fCaps, on && master ? th.t1 : pal.dim, 1, 0);
        const int hid = 200 + e.on;
        drawButton (x1 - 48, kEqHy - 9, x1 - 10, kEqHy + 9, on ? "ON" : "OFF", on, hot == hid);
        if (e.shapeK >= 0)
        {
            const double sx1 = x1 - 56, sx0 = sx1 - 60, xm = sx0 + 30;
            const bool shelf = get (e.shapeK) >= 0.5f;
            const int base = 700 + 2 * e.shapeK;
            roundRect (sx0, kEqHy - 9, sx1, kEqHy + 9, 9, pal.pill, 1);
            if (shelf) roundRect (sx0, kEqHy - 9, xm, kEqHy + 9, 9, th.ac, 1);
            else roundRect (xm, kEqHy - 9, sx1, kEqHy + 9, 9, th.ac, 1);
            drawEqShape ((sx0 + xm) / 2, kEqHy, b == 1 ? 1 : 0, shelf ? th.dk : (hot == base ? th.t1 : th.t2));
            drawEqShape ((xm + sx1) / 2, kEqHy, 2, shelf ? (hot == base + 1 ? th.t1 : th.t2) : th.dk);
        }
    }
}

void HexGui::drawFlowBackground (int width, int height)
{
    Gfx& g = *gfx;
    const int key[4] = { width, height, thl, expanded ? 1 : 0 };
    if (std::equal (key, key + 4, bgKey))
    {
        g.blit (7);
        return;
    }
    std::copy (key, key + 4, bgKey);
    g.setImage (7, width, height);
    g.setDest (7);
    const double hb = 60;
    for (int py = 0; py < (int) std::ceil (gsy (hb)); ++py)
    {
        const Rgb c = mixc (pal.hdrTop, pal.hdrBot, (py + 0.5) / gsy (hb));
        g.set (c.r, c.g, c.b, 1);
        g.rect (0, py, width, 1);
    }
    for (int py = (int) std::floor (gsy (hb)); py < (int) std::ceil (gsy (kBarY0)); ++py)
    {
        const double y = (py + 0.5) / sc;
        for (int px = 0; px < width; px += 1)
        {
            const double x = (px + 0.5 - ox) / sc;
            const double dx = (x - 530) / 470, dy = (y - 200) / 230;
            Rgb c = mixc (pal.mainEdge, pal.main, std::exp (-(dx * dx + dy * dy)));
            c = mixc (c, pal.mainLow, sstep ((y - 300) / 160));
            g.set (c.r, c.g, c.b, 1);
            g.pixel (px, py, 1);
        }
    }
    hline (0, kW, hb, { 0, 0, 0 }, 0.45);
    const Rgb card = mixc (mulc (th.bg0, 0.42), { 0, 0, 0 }, 0.1), edge = mixc (card, th.ac, 0.16);
    for (int i = 0; i < 4; ++i)
    {
        roundRect (kCardX0[i], kCardY0, kCardX1[i], kCardY1, 12, edge, 1);
        roundRect (kCardX0[i] + 1, kCardY0 + 1, kCardX1[i] - 1, kCardY1 - 1, 11, card, 1);
    }
    fillRect (0, kBarY0, kW, kBarY1, pal.advBar, 1);
    hline (0, kW, kBarY0, { 0, 0, 0 }, 0.45);
    if (expanded)
    {
        for (int py = (int) std::floor (gsy (kBarY1)); py < height; ++py)
        {
            const Rgb c = mixc (pal.panel, pal.panelBot, clampd (((py + 0.5) / sc - kBarY1) / 160, 0, 1));
            g.set (c.r, c.g, c.b, 1);
            g.rect (0, py, width, 1);
        }
        hline (0, kW, kBarY1, { 0, 0, 0 }, 0.3);
    }
    g.setDest (-1);
    g.blit (7);
}

void HexGui::drawStage (double x0, const char* name)
{
    text (x0 + 16, 100, name, fCaps, th.t2, 1, 0);
}

void HexGui::drawFlowMeter (int r, double x0, double y0, double x1, double y1, bool vertical)
{
    const double t = clampd (get (kMeterBase + r), 0, 1), pos = t * (kDots - 1);
    const double len = vertical ? y1 - y0 : x1 - x0, seg = len / kDots, gap = std::min (2.0, seg * 0.3);
    for (int j = 0; j < kDots; ++j)
    {
        const Rgb off = j < 18 ? pal.dotOff : pal.dotOffHi;
        const Rgb lit = j < 18 ? mixc (mixc (pal.main, th.ac, 0.55), th.ac, j / 17.0) : th.a2;
        const double f = t > 1e-4 ? clampd (pos - j + 1, 0, 1) : 0;
        const Rgb c = mixc (off, lit, f);
        if (vertical) roundRect (x0, y1 - (j + 1) * seg + gap / 2, x1, y1 - j * seg - gap / 2, 1.5, c, 1);
        else roundRect (x0 + j * seg + gap / 2, y0, x0 + (j + 1) * seg - gap / 2, y1, 1.5, c, 1);
    }
}

void HexGui::drawFlow()
{
    Gfx& g = *gfx;
    drawFlowBackground (g.width(), g.height());
    {
        const Theme current = th;
        std::vector<Rgb> ramp;
        for (int t : { 6, 1, 5, 2, 4, 3 })
        {
            applyTheme (t);
            ramp.push_back (th.ac);
        }
        th = current;
        title (0, 24, 42, 24, th.su, 57.5, th.ti, 136.0, ramp);
    }
    title (1, 24 + titleWidth (0, 24) + 13, 30, 12, th.su);
    text (24 + titleWidth (0, 24) + 13, 39, "WITH WEAVE TECHNOLOGY", fCaps, th.ti, 1, 0);

    if (bank.captures)
    {
        roundRect (838, 16, 946, 40, 12, hot == 901 ? mulc (pal.hdrTop, 1.5) : mulc (pal.hdrTop, 1.25), 1);
        disc (852, 28, 4, th.ac, th.ac, 1);
        text (864, 28, bank.capturesOn ? "LS CAPTURES" : "SAMPLICITY", fCaps, th.t2, 1, 0);
    }
    else if (bank.capturesOffer)
    {
        roundRect (838, 16, 946, 40, 12, hot == 901 ? mulc (pal.hdrTop, 1.5) : mulc (pal.hdrTop, 1.25), 1);
        const auto st = host.setupState();
        if (setupBusy())
        {
            disc (852, 28, 4, th.ac, th.ac, 0.5 + 0.5 * std::sin (now * 5));
            const int pct = st.total > 0 ? (int) (100.0 * st.done / st.total) : 0;
            text (864, 28, st.phase == SetupState::kChecking ? "CHECKING" : "ADDING " + std::to_string (pct) + "%", fCaps, th.t2, 1, 0);
        }
        else
        {
            line (848, 28, 856, 28, 1.6, th.t3, 1);
            line (852, 24, 852, 32, 1.6, th.t3, 1);
            text (864, 28, "LS CAPTURES", fCaps, th.t3, 1, 0);
        }
    }
    const bool themeHot = hot == 900;
    roundRect (960, 16, 1045, 40, 12, themeHot ? mulc (pal.hdrTop, 1.5) : mulc (pal.hdrTop, 1.25), 1);
    disc (974, 28, 4, th.ac, th.ac, 1);
    text (986, 28, kThemeNames[std::max (0, std::min (6, themeIndex))], fUi, th.t2, 1, 0);

    for (int id : { 313, 314 })
    {
        const double x0 = (id == 313 ? 352 : 762) + kPbx;
        roundRect (x0, 10, x0 + 38, 50, 8, hot == id ? pal.pillSel : pal.pill, 1);
        drawChevron (x0 + 19, 30, id == 313 ? -1 : 1, th.ac, hot == id ? 1 : 0.85, 12);
    }
    roundRect (396 + kPbx, 10, 756 + kPbx, 50, 8, pal.lcd, 1);
    double cx1 = 532 + kPbx;
    for (const Hit& h : hits) if (h.id == 312) cx1 = h.x1;
    if (hot == 312) roundRect (396 + kPbx, 10, cx1, 50, 8, mixc (pal.lcd, th.t1, 0.06), 1);
    vline (cx1, 18, 42, mixc (pal.lcd, th.t3, 0.35), 1);
    text ((396 + kPbx + cx1) / 2, 30, categoryLabel(), fCaps, hot == 312 ? th.t1 : th.t2, 1, 1);
    {
        cur = currentProgram();
        std::string pn = bank.programs[std::max (0, std::min (bank.numPrograms - 1, prog))].name;
        if (cur < 0) pn += " *";
        const double room = 756 + kPbx - cx1 - 28;
        auto width = [this] (const std::string& t, int f) { double tw, tht; gfx->useFont (f); gfx->measure (t, tw, tht); return tw / sc; };
        int f = fLcdSmall;
        for (int cand : { fLcdSmall, fLcdTiny }) { f = cand; if (width (pn, cand) <= room) break; }
        if (width (pn, f) > room)
        {
            while (pn.size() > 1 && width (pn + "\xe2\x80\xa6", f) > room) pn.pop_back();
            pn += "\xe2\x80\xa6";
        }
        glowText ((cx1 + 756 + kPbx) / 2, 31, pn, f, th.ac, hot == 315 ? 1 : 0.95, 1);
    }

    drawStage (kCardX0[0], "LEVELS");
    drawStage (kCardX0[1], "EARLY");
    drawStage (kCardX0[2], "LATE TAIL");
    drawStage (kCardX0[3], "OUTPUT");
    for (int i = 1; i < 3; ++i) drawChevron ((kCardX1[i] + kCardX0[i + 1]) / 2, 258, 1, pal.dim, 0.8, 12);

    static const char* const ticks[6] = { "-60", "-24", "-12", "-6", "0", "+6" };
    static const int tickIdx[6] = { 0, 2, 3, 4, 6, 8 };
    static const char* const names[GuiMeters::kLevels] = { "IN", "OUT", "REVERB", "VLF" };
    static const int order[GuiMeters::kLevels] = { GuiMeters::kIn, GuiMeters::kWet, GuiMeters::kVlf, GuiMeters::kOut };
    const double my0 = 130, my1 = 400, mseg = (my1 - my0) / kDots, step = 40;
    const double cm = (kCardX0[0] + kCardX1[0]) / 2 + 14;
    if (surroundView()) drawSurroundLevels();
    for (int i = 0; i < (surroundView() ? 0 : 6); ++i)
    {
        const double y = my1 - (tickIdx[i] * 3 + 0.5) * mseg;
        text (cm - 1.5 * step - 17, y, ticks[i], fTick, pal.dim, 0.9, 2);
    }
    for (int i = 0; i < (surroundView() ? 0 : (int) GuiMeters::kLevels); ++i)
    {
        const double cx = cm + (i - 1.5) * step;
        drawFlowMeter (order[i], cx - 7, my0, cx + 7, my1, true);
        text (cx, 420, names[order[i]], fTick, pal.dim, 1, 1);
    }

    for (const SliderDef& s : sliders) if (s.label) drawSlider (s, hot == 100 + s.k || dragK == s.k);

    const bool eq = panelTab == kEqTab;
    const double by = (kBarY0 + kBarY1) / 2;
    const Rgb advC = expanded && ! eq ? th.ac : (hot == 332 || hot == 417 ? th.t1 : pal.dim);
    const Rgb eqC = expanded && eq ? th.ac : (hot == 331 || hot == 416 ? th.t1 : pal.dim);
    text (24, by, "ADVANCED CONTROLS", fTab, advC, 1, 0);
    text (1022, by, "MASTER EQUALISER", fTab, eqC, 1, 2);
    drawPower (1039, by, 6, get (47) >= 0.5f, hot == 247);
    {
        const Rgb ac = hot == 330 ? th.a2 : (expanded ? th.ac : pal.dim);
        g.set (ac.r, ac.g, ac.b, 1);
        if (expanded) g.triangle (gsx (525), gsy (by + 2.5), gsx (535), gsy (by + 2.5), gsx (530), gsy (by - 2.5));
        else g.triangle (gsx (525), gsy (by - 2.5), gsx (535), gsy (by - 2.5), gsx (530), gsy (by + 2.5));
    }
    if (expanded) drawPanelBody (kPanelDy);

    const bool eqOff = get (47) < 0.5f;
    for (size_t i = 0; i < knobs.size(); ++i)
    {
        const KnobDef& d = knobs[i];
        const bool idle = i >= nFace && eq && eqOff;
        drawKnob (d, hot == d.k || dragK == d.k, i >= nFace, idle ? 0.55 : 1.0);
    }
    {
        const double k1 = kx[1], y0 = ky[0];
        kx[1] = 2 * kLockX - kx[0];
        ky[0] = kLockY - 43;
        lockIcon (hot == 920);
        kx[1] = k1; ky[0] = y0;
    }
}

std::unique_ptr<AmbienceGui> makeGui (const Bank& bank, GuiHost& host)
{
    if (bank.variant == 2) return std::make_unique<HexGui> (bank, host);
    return std::make_unique<AmbienceGui> (bank, host);
}

int guiWidthFor (const Bank& bank) { return bank.variant == 2 ? HexGui::kW : AmbienceGui::kWidth; }
int guiHeightFor (const Bank& bank) { return bank.variant == 2 ? HexGui::kCollapsedH : AmbienceGui::heightFor (bank); }

// Surround

bool HexGui::surroundView() const { return get (kMeterBase + GuiMeters::kChannels) > 2.5f; }
unsigned HexGui::rowMaskNow() const { return (unsigned) std::lround (get (kMeterBase + GuiMeters::kMask)); }
int HexGui::wetParam (int row) const
{
    return (meterView == 2 ? GuiSurround::kTrim0 : meterView == 3 ? GuiSurround::kDelay0 : GuiSurround::kWidth0) + row;
}

void HexGui::openMeterMenu()
{
    if (! host.hasNativeMenus()) { meterView = (meterView + 1) % 5; return; }
    std::vector<MenuItem> items;
    items.push_back ({ "Audio Meters", 0, false, true });
    for (int i = 0; i < 5; ++i) items.push_back ({ kMeterViewNames[i], 1 + i, meterView == i, false });
    double x0 = 0, y1 = 0, w = 0;
    for (const Hit& h : hits) if (h.id == 6000) { x0 = h.x0; y1 = h.y1; w = h.x1 - h.x0; }
    popup (items, gsx (x0), gsy (y1), std::max (w, 150.0) * sc, 0, [this] (int id) { if (id > 0) meterView = id - 1; });
}

namespace
{
int rowCount (unsigned mask)
{
    int n = 0;
    for (int r = 0; r < GuiSurround::kNumRows; ++r) n += (mask >> r) & 1u;
    return std::max (1, n);
}
double flowStep (int n) { return std::min (44.0, 264.0 / (n + 2.75)); }
double flowY (int n, double u) { return 154 + u * flowStep (n); }
double flowBar (int n) { return clampd (flowStep (n) * 0.2, 6, 9) / 2; }
}

void HexGui::layoutSurround()
{
    if (! surroundView()) return;
    if (! kFlow) { layoutSurroundClassic(); return; }
    const double x0 = kCardX0[0], x1 = kCardX1[0];
    hits.push_back ({ x1 - 106, 90, x1 - 14, 110, 6000 });
    if (meterView < 2) return;
    const unsigned mask = rowMaskNow();
    int i = 0;
    for (int r = 0; r < GuiSurround::kNumRows; ++r)
    {
        if (! (mask & (1u << r))) continue;
        const double y = flowY (rowCount (mask), i);
        ++i;
        if (meterView == 4 && r == 1) continue;
        sliders.push_back ({ wetParam (r), x0 + 74, x1 - 62, y, nullptr, false });
    }
}


void HexGui::drawSurroundLevels()
{
    const double x0 = kCardX0[0], x1 = kCardX1[0], mx0 = x0 + 74, mx1 = x1 - 16;
    for (const Hit& h : hits)
        if (h.id == 6000)
        {
            roundRect (h.x0, h.y0, h.x1, h.y1, 10, hot == 6000 ? pal.pillSel : pal.pill, 1);
            text ((h.x0 + h.x1) / 2 - 5, (h.y0 + h.y1) / 2, kMeterViewShort[meterView], fTick, th.t2, 1, 1);
            const Rgb c = th.t3;
            gfx->set (c.r, c.g, c.b, 1);
            gfx->triangle (gsx (h.x1 - 16), gsy (98), gsx (h.x1 - 8), gsy (98), gsx (h.x1 - 12), gsy (103));
        }
    const unsigned mask = rowMaskNow();
    const int n = rowCount (mask);
    const double bh = flowBar (n);
    int i = 0;
    for (int r = 0; r < GuiSurround::kNumRows; ++r)
    {
        if (! (mask & (1u << r))) continue;
        const double y = flowY (n, i++);
        text (x0 + 16, y, kRowNames[r], fTick, pal.label, 1, 0);
        if (meterView < 2)
        {
            drawFlowMeter ((meterView == 0 ? GuiMeters::kInRow0 : GuiMeters::kOutRow0) + r, mx0, y - bh, mx1, y + bh, false);
            continue;
        }
        if (meterView == 4 && r == 1) { text (x1 - 14, y, "N/A", fTick, pal.dim, 1, 2); continue; }
        const int k = wetParam (r);
        const double v = clampd (get (k), 0, 1), sx0 = mx0, sx1 = x1 - 62;
        const bool hv = hot == 100 + k || dragK == k;
        roundRect (sx0, y - 2, sx1, y + 2, 2, pal.sliderTrack, 1);
        if (v > 0.002) roundRect (sx0, y - 2, sx0 + (sx1 - sx0) * v, y + 2, 2, mulc (th.ac, 0.9), 1);
        disc (sx0 + (sx1 - sx0) * v, y, hv ? 5.6 : 5, mixc (th.ac, { 1, 1, 1 }, 0.08), mulc (th.ac, 0.92), 1);
        text (x1 - 14, y, host.valueText (k, v), fTick, th.ac, 1, 2);
    }
    static const char* const heads[5] = { "INPUT \xc2\xb7 BY SPEAKER ROW", "OUTPUT \xc2\xb7 BY SPEAKER ROW", "WET TRIM \xc2\xb7 BY SPEAKER ROW",
                                          "WET DELAY \xc2\xb7 BY SPEAKER ROW", "WET WIDTH \xc2\xb7 BY SPEAKER ROW" };
    text (x0 + 16, 125, heads[meterView], fTick, pal.dim, 1, 0);
    text (x0 + 16, flowY (n, n + 0.2), "WET \xc2\xb7 ALL SPEAKERS", fTick, pal.dim, 1, 0);
    static const char* const dn[2] = { "REVERB", "VLF" };
    for (int j = 0; j < 2; ++j)
    {
        const double y = flowY (n, n + 0.9 + j);
        text (x0 + 16, y, dn[j], fTick, pal.label, 1, 0);
        drawFlowMeter (GuiMeters::kWet + j, mx0, y - bh, mx1, y + bh, false);
    }
    static const char* const ticks[5] = { "-60", "-24", "-6", "0", "+6" };
    static const int tickIdx[5] = { 0, 2, 4, 6, 8 };
    const double seg = (mx1 - mx0) / kDots, ty = flowY (n, n + 2.6);
    text (x0 + 16, ty, "dB", fTick, pal.dim, 0.75, 0);
    for (int t = 0; t < 5; ++t)
        text (mx0 + (tickIdx[t] * 3 + 0.5) * seg, ty, ticks[t], fTick, pal.dim, 0.9, 1);
}

#ifndef SKYLOOM7_PRIVATE_SKIN
void HexGui::layoutClassic() {}
void HexGui::layoutEqClassic (double) {}
void HexGui::drawEqClassic (double) {}
void HexGui::layoutSurroundClassic() {}
void HexGui::drawClassic (int, int) {}
void HexGui::openOptionsMenu() {}
#endif
}
