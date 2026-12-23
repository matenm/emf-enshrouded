// Beastmaster Window: Beastmaster's Beasts window in the game's look. It only draws. Beastmaster (the Lua mod) sends the
// window's model through Kiln's bridge ("beastmaster-window:ui.show" v1: {opening, model}; no model closes it) and gets
// the clicks back ("beastmaster-window:ui.action" v1: {opening, kind = "click" | "rename" | "closed", key, text}).
// The model is beasts_window.lua's W:model: the list on the left, the selected beast's card on the right.
using System.Collections.Concurrent;
using System.Text.Json;
using Kiln;

namespace BeastmasterWindow;

public sealed class BeastmasterWindowMod : Mod
{
    private sealed record Row(string Key, string Title, string Sub, string Trail, string Badge, string Pic, bool Sel, bool Off);
    private sealed record Line(string Text, string Tip);
    private sealed record Button(string Key, string Text, bool Off, string Tip);
    private sealed record Card(string Name, string Caption, string Pic, float Fps, float Loyalty, Line[] Lines,
        string TalentsHead, Button[] Talents, bool ResetOff);
    private sealed record Model(string Title, string Note, string Empty, string Counter, Row[] Rows, Card? Card, Button[] Actions, Button? Pack);

    private const int NameBytes = 60;  // a name is 1-20 characters (Beastmaster checks it)

    private readonly object _gate = new();
    private Model? _model;
    private long _opening;
    private bool _wantOpen, _wantClose;
    private readonly ConcurrentQueue<JsonElement> _out = new();
    private EmfLuaHook? _action;
    private UiScreen? _screen;
    private readonly UiKit _kit = new();
    private readonly UiScrollList _list = new() { Selected = -1 };
    private readonly Dictionary<string, UiImage?[]> _pictures = new();
    private string _rename = "", _renameFor = "";
    private readonly System.Diagnostics.Stopwatch _clock = System.Diagnostics.Stopwatch.StartNew();
    private static readonly UiHint[] Hints = [new(UiHintAction.Confirm, "Select"), new(UiHintAction.Back, "Close")];

    public override void OnLoad()
    {
        _action = Context.EmfLua.Hook("ui.action", 1);
        Context.EmfLua.Provide("ui.show", 1, Show);
        Context.Tick.Pre += OnTick;
        if (!Ui.Available) return;  // a dedicated server: ui.show answers that it cannot
        _screen = Ui.Screen("Beasts", Draw, new UiScreenOptions { Width = 1560, Height = 940 });
        _screen.Closed += () => Send("closed");
    }

    // ---- the bridge ----
    private JsonElement Show(string script, JsonElement req)
    {
        if (_screen is null) return JsonSerializer.SerializeToElement(new { ok = false, error = "no game UI here" });
        if (req.ValueKind != JsonValueKind.Object) return JsonSerializer.SerializeToElement(new { ok = false, error = "not a table" });
        var opening = req.TryGetProperty("opening", out var o) && o.ValueKind == JsonValueKind.Number ? o.GetInt64() : 0;
        var model = req.TryGetProperty("model", out var m) && m.ValueKind == JsonValueKind.Object ? Parse(m) : null;
        lock (_gate)
        {
            if (model is null)
            {
                if (opening == _opening) _wantClose = true;
            }
            else
            {
                _model = model;
                _opening = opening;
                _wantOpen = true;
                _wantClose = false;
            }
        }
        return JsonSerializer.SerializeToElement(new { ok = true });
    }

    private static string Str(JsonElement e, string key) =>
        e.TryGetProperty(key, out var v) && v.ValueKind == JsonValueKind.String ? v.GetString() ?? "" : "";
    private static bool Flag(JsonElement e, string key) => e.TryGetProperty(key, out var v) && v.ValueKind == JsonValueKind.True;
    private static float Num(JsonElement e, string key, float or) =>
        e.TryGetProperty(key, out var v) && v.ValueKind == JsonValueKind.Number ? v.GetSingle() : or;
    private static IEnumerable<JsonElement> Each(JsonElement e, string key) =>
        e.TryGetProperty(key, out var v) && v.ValueKind == JsonValueKind.Array ? v.EnumerateArray().ToArray() : [];
    private static Button ButtonOf(JsonElement e) => new(Str(e, "key"), Str(e, "text"), Flag(e, "off"), Str(e, "tip"));

    private static Model Parse(JsonElement m)
    {
        var rows = Each(m, "rows").Select(r => new Row(Str(r, "key"), Str(r, "title"), Str(r, "sub"),
            Str(r, "trail"), Str(r, "badge"), Str(r, "pic"), Flag(r, "sel"), Flag(r, "off"))).ToArray();
        Card? card = null;
        if (m.TryGetProperty("card", out var c) && c.ValueKind == JsonValueKind.Object)
            card = new Card(Str(c, "name"), Str(c, "caption"), Str(c, "pic"), Num(c, "fps", 8), Num(c, "loyalty", 0),
                Each(c, "lines").Select(l => new Line(Str(l, "v"), Str(l, "tip"))).ToArray(),
                Str(c, "talents_head"), Each(c, "talents").Select(ButtonOf).ToArray(), Flag(c, "reset_off"));
        Button? pack = m.TryGetProperty("pack", out var p) && p.ValueKind == JsonValueKind.Object ? ButtonOf(p) with { Key = "pack" } : null;
        return new Model(Str(m, "title"), Str(m, "note"), Str(m, "empty"), Str(m, "counter"), rows, card, Each(m, "actions").Select(ButtonOf).ToArray(), pack);
    }

    // Opening and closing the screen and telling Lua happen here: a hook only publishes on the world's own thread.
    private void OnTick(in TickInfo tick)
    {
        bool open, close;
        lock (_gate)
        {
            (open, close) = (_wantOpen, _wantClose);
            _wantOpen = _wantClose = false;
        }
        if (_screen is not null)
        {
            if (close && _screen.IsOpen) _screen.Close();
            else if (open && !_screen.IsOpen) _screen.Open();
        }
        while (_out.TryDequeue(out var action)) _action!.Publish(action);
    }

    private void Send(string kind, string? key = null, string? text = null)
    {
        long opening;
        lock (_gate) opening = _opening;
        _out.Enqueue(JsonSerializer.SerializeToElement(new { opening, kind, key, text }));
    }

    // ---- the pictures: the portraits EMF's cache holds for Beastmaster (a turn of the creature, one PNG a frame) ----
    private UiImage?[] Frames(string key)
    {
        if (_pictures.TryGetValue(key, out var frames)) return frames;
        frames = [];
        try
        {
            var dir = Path.Combine(Path.GetDirectoryName(Environment.ProcessPath) ?? ".", "emf", "cache", "portraits", key);
            if (key.Length > 0 && key.IndexOfAny(['/', '\\', ':']) < 0 && !key.Contains("..") && Directory.Exists(dir))
                frames = Directory.GetFiles(dir, "*.png").OrderBy(f => f, StringComparer.Ordinal).Take(64)
                    .Select(f => (UiImage?)Ui.LoadImage(File.ReadAllBytes(f))).ToArray();
        }
        catch (Exception e)
        {
            Log.Info($"no picture for {key}: {e.Message}");
        }
        _pictures[key] = frames;
        return frames;
    }

    private UiImage? Picture(string key, float fps = 0)
    {
        var frames = Frames(key);
        if (frames.Length == 0) return null;
        return frames[fps > 0 ? (int)(_clock.Elapsed.TotalSeconds * fps) % frames.Length : 0];
    }

    // ---- the screen ----
    private void Draw(UiDraw ui)
    {
        Model? model;
        lock (_gate) model = _model;
        if (model is null) return;
        var k = _kit.Begin(ui);
        var area = k.ContentArea;
        var hintH = k.U(k.Tokens.Metric(UiMetric.FooterHeight) * 0.7f);
        var body = new UiRect(area.X, area.Y, area.Width, area.Height - hintH - k.U(10));
        var (book, info) = k.Split(body);
        var bh = k.U(k.Tokens.Metric(UiMetric.ButtonHeight));

        k.At(book.X, book.Y);
        if (ui.BeginGamePanel("##bm.book", UiPanelStyle.Book, book.Width / k.Scale, book.Height / k.Scale))
        {
            try
            {
                k.BookHead(book, "Your beasts", model.Counter.Length > 0 ? model.Counter : null);
                var (search, list, foot) = k.BookLayout(book);
                var top = search.Y;  // no search box: the list starts where it would be
                k.At(list.X, top);
                if (ui.BeginChild("##bm.rows", list.Width, list.Y + list.Height - top, UiChildFlags.NavFlattened,
                        UiWindowFlags.NoBackground | UiWindowFlags.NoScrollbar | UiWindowFlags.NoScrollWithMouse))
                {
                    if (_list.Begin(ui, "bm.list", model.Rows.Length, k.Tokens.Metric(UiMetric.LibraryRow)))
                    {
                        foreach (var i in _list.Visible)
                        {
                            var r = model.Rows[i];
                            var row = new UiRowContent { Title = r.Title, Subtitle = r.Sub, Trailing = r.Trail, Icon = Picture(r.Pic),
                                Badge = r.Badge.Length > 0 ? r.Badge : null };
                            if (ui.ListRow("##bm.row" + i, row, new UiWidgetOptions { Selected = r.Sel, Disabled = r.Off }) && r.Key.Length > 0)
                                Send("click", r.Key);
                        }
                        _list.End();
                    }
                }
                ui.EndChild();
                k.BookFoot(foot, model.Rows.Length == 0 ? null : k.RangeText(_list));
                if (model.Pack is { } pack)
                {
                    ui.PlaceNextWidget(foot.X + foot.Width - k.U(330), foot.Y + foot.Height - bh, foot.X + foot.Width, foot.Y + foot.Height);
                    if (ui.ActionButton($"Pack beast: {pack.Text}##bm.pack", UiButtonKind.Secondary, new UiWidgetOptions { Disabled = pack.Off }))
                        Send("click", "pack");
                }
            }
            finally { ui.EndGamePanel(); }
        }

        k.At(info.X, info.Y);
        if (ui.BeginGamePanel("##bm.info", UiPanelStyle.Framed, info.Width / k.Scale, info.Height / k.Scale))
        {
            try
            {
                float x0 = info.X + k.U(35), x1 = info.X + info.Width - k.U(35);
                var bottom = k.InspectorFootBottom(info);
                if (model.Card is not { } card)
                {
                    var y0 = k.InspectorTop(info, (UiImage?)null, "Beastmaster", "Your beasts");
                    k.Paragraph(x0, y0, x1 - x0, model.Empty.Length > 0 ? model.Empty : "Pick a beast on the left.",
                        GameTextStyle.UiBody, 24, UiToken.Sub, maxLines: 4, lineGap: 1.36f);
                }
                else
                {
                    if (_renameFor != card.Name) (_rename, _renameFor) = (card.Name, card.Name);
                    var y = k.InspectorTop(info, Picture(card.Pic, card.Fps), card.Caption, card.Name);
                    ui.PlaceNextWidget(x0, y, x1, y + k.U(26));
                    ui.Meter("##bm.loyalty", Math.Clamp(card.Loyalty, 0, 1), "Loyalty");
                    y += k.U(40);
                    foreach (var line in card.Lines)
                        y += k.Paragraph(x0, y, x1 - x0, line.Text, GameTextStyle.UiBody, 21, UiToken.Sub, maxLines: 2, lineGap: 1.3f) + k.U(4);
                    y = k.Divider(x0, x1, y + k.U(6), "Talents", card.TalentsHead.Replace("Talents: ", ""));
                    var th = k.U(36);
                    var half = (x1 - x0) / 2;
                    for (var i = 0; i < card.Talents.Length; i++)  // two columns
                    {
                        var t = card.Talents[i];
                        float tx = x0 + (i % 2) * half, ty = y + (i / 2) * th;
                        ui.PlaceNextWidget(tx, ty, tx + k.U(44), ty + th - k.U(6));
                        if (ui.ActionButton("+##bm.t" + i, UiButtonKind.Secondary, new UiWidgetOptions { Disabled = t.Off })) Send("click", t.Key);
                        if (t.Tip.Length > 0) ui.Tooltip(t.Tip);
                        k.Text(tx + k.U(54), ty + k.U(3), t.Text, GameTextStyle.UiBody, 21, UiToken.Ink);
                    }
                    y += (card.Talents.Length + 1) / 2 * th;
                    ui.PlaceNextWidget(x0, y + k.U(4), x0 + k.U(220), y + k.U(4) + th);
                    if (ui.ActionButton("Reset talents##bm.reset", UiButtonKind.Secondary, new UiWidgetOptions { Disabled = card.ResetOff }))
                        Send("click", "reset_talents");

                    // from the bottom up: the actions, the name box
                    var n = Math.Max(1, model.Actions.Length);
                    var gap = k.U(10);
                    var w = (x1 - x0 - gap * (n - 1)) / n;
                    for (var i = 0; i < model.Actions.Length; i++)
                    {
                        var a = model.Actions[i];
                        var ax = x0 + i * (w + gap);
                        ui.PlaceNextWidget(ax, bottom - bh, ax + w, bottom);
                        var kind = a.Key == "release" ? UiButtonKind.Destructive : i == 0 ? UiButtonKind.Primary : UiButtonKind.Secondary;
                        if (ui.ActionButton($"{a.Text}##bm.a.{a.Key}", kind, new UiWidgetOptions { Disabled = a.Off })) Send("click", a.Key);
                        if (a.Tip.Length > 0) ui.Tooltip(a.Tip);
                    }
                    var ry = bottom - bh * 2 - k.U(14);
                    ui.PlaceNextWidget(x0, ry, x1 - k.U(190), ry + bh);
                    ui.TextBox("##bm.rename", ref _rename, "New name", NameBytes);
                    ui.PlaceNextWidget(x1 - k.U(180), ry, x1, ry + bh);
                    if (ui.ActionButton("Rename##bm.dorename", UiButtonKind.Secondary,
                            new UiWidgetOptions { Disabled = _rename.Trim().Length == 0 || _rename.Trim() == card.Name }))
                        Send("rename", null, _rename);
                }
            }
            finally { ui.EndGamePanel(); }
        }

        var footRect = new UiRect(area.X, area.Y + area.Height - hintH, area.Width, hintH);
        var (barW, _) = ui.MeasureHintBar(Hints);
        // what the last click did, left of the key hints
        k.Paragraph(footRect.X + k.U(8), footRect.Y + k.U(10), footRect.Width - barW - k.U(40), model.Note, GameTextStyle.UiBody, 22,
            UiToken.Gold, maxLines: 1);
        ui.PlaceNextWidget(footRect.X + footRect.Width - barW, footRect.Y, footRect.X + footRect.Width, footRect.Y + footRect.Height);
        ui.HintBar(Hints);
    }
}
