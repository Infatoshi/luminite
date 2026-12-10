using System;
using System.Collections.Generic;
using System.IO;
using System.Reflection;
using System.Runtime.Loader;
using System.Text.Json;
using Microsoft.Xna.Framework;
using Microsoft.Xna.Framework.Graphics;
using Terraria;
using Terraria.Social;
using TMain = Terraria.Main;

internal static class VisualOracleProgram
{
    static string _binDir = "/data/luminite_parity/oracle-bin";

    class BatchItem
    {
        public string name { get; set; }
        public string scenario { get; set; }
        public string out_png { get; set; }
        public float? cam_x { get; set; }
        public float? cam_y { get; set; }
    }

    static void SetupAssemblyResolver()
    {
        var dllMap = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
        foreach (var path in Directory.EnumerateFiles(_binDir, "*.dll", SearchOption.AllDirectories))
        {
            if (path.Contains("/ref/") || path.Contains("/runtimes/win") || path.Contains("/runtimes/osx"))
                continue;
            var name = Path.GetFileNameWithoutExtension(path);
            bool isLinuxRt = path.Contains("/runtimes/linux");
            if (!dllMap.ContainsKey(name) || isLinuxRt)
                dllMap[name] = path;
        }
        AssemblyLoadContext.Default.Resolving += (ctx, asmName) =>
        {
            if (asmName.Name != null && dllMap.TryGetValue(asmName.Name, out var p))
                return ctx.LoadFromAssemblyPath(p);
            return null;
        };
    }

    static int Main(string[] args)
    {
        SetupAssemblyResolver();
        return Run(args);
    }

    static int Run(string[] args)
    {
        string scenario = null;
        string outPng = null;
        string batchJson = null;
        string metaOut = null;
        int width = 960, height = 720;
        float? camX = null, camY = null;

        for (int i = 0; i < args.Length; i++)
        {
            if (args[i] == "--scenario" && i + 1 < args.Length) scenario = args[++i];
            else if (args[i] == "--out" && i + 1 < args.Length) outPng = args[++i];
            else if (args[i] == "--batch" && i + 1 < args.Length) batchJson = args[++i];
            else if (args[i] == "--meta-out" && i + 1 < args.Length) metaOut = args[++i];
            else if (args[i] == "--width" && i + 1 < args.Length) width = int.Parse(args[++i]);
            else if (args[i] == "--height" && i + 1 < args.Length) height = int.Parse(args[++i]);
            else if (args[i] == "--cam-x" && i + 1 < args.Length) camX = float.Parse(args[++i]);
            else if (args[i] == "--cam-y" && i + 1 < args.Length) camY = float.Parse(args[++i]);
        }

        var items = new List<BatchItem>();
        if (!string.IsNullOrEmpty(batchJson))
        {
            items = JsonSerializer.Deserialize<List<BatchItem>>(File.ReadAllText(batchJson));
        }
        else if (!string.IsNullOrEmpty(scenario) && !string.IsNullOrEmpty(outPng))
        {
            items.Add(new BatchItem { name = "single", scenario = scenario, out_png = outPng, cam_x = camX, cam_y = camY });
        }
        else
        {
            Console.Error.WriteLine("usage: VisualOracle (--scenario PATH --out PNG | --batch MANIFEST.json) [--width 960] [--height 720]");
            return 2;
        }

        Environment.CurrentDirectory = _binDir;
        string saveDir = "/tmp/visual-oracle-save";
        Directory.CreateDirectory(saveDir);
        Terraria.Program.LaunchParameters["-tmlsavedirectory"] = saveDir;
        Terraria.Program.SavePath = saveDir;
        TMain.dedServ = false;
        TMain.showSplash = false;
        Terraria.Localization.LanguageManager.Instance.SetLanguage(Terraria.Localization.GameCulture.DefaultCulture);
        var mlType = typeof(TMain).Assembly.GetType("Terraria.ModLoader.ModLoader");
        mlType?.GetMethod("EngineInit", BindingFlags.Static | BindingFlags.Public | BindingFlags.NonPublic)?.Invoke(null, null);

        using var game = new TMain();
        Terraria.Lang.InitializeLegacyLocalization();
        SocialAPI.Initialize(SocialMode.None);
        TMain.screenWidth = width;
        TMain.screenHeight = height;
        TMain.PendingResolutionWidth = width;
        TMain.PendingResolutionHeight = height;
        TMain.hideUI = true;
        TMain.gameMenu = false;

        var graphicsField = typeof(TMain).GetField("graphics", BindingFlags.Static | BindingFlags.Public | BindingFlags.NonPublic);
        var gdm = graphicsField?.GetValue(null) as GraphicsDeviceManager;
        if (gdm != null)
        {
            gdm.PreferredBackBufferWidth = width;
            gdm.PreferredBackBufferHeight = height;
            gdm.ApplyChanges();
        }
        var doInit = typeof(Game).GetMethod("Initialize", BindingFlags.Instance | BindingFlags.NonPublic);
        doInit.Invoke(game, null);
        var loadField = typeof(TMain).GetField("_gameContentLoadProcess", BindingFlags.Instance | BindingFlags.NonPublic);
        if (loadField?.GetValue(game) is System.Collections.IEnumerator loadProc)
        {
            while (loadProc.MoveNext())
                TMain.Assets.TransferCompletedAssets();
        }
        var initAlmost = typeof(TMain).GetMethod("Initialize_AlmostEverything", BindingFlags.Instance | BindingFlags.NonPublic);
        try { initAlmost?.Invoke(game, null); } catch { }
        mlType?.GetMethod("Load", BindingFlags.Static | BindingFlags.Public | BindingFlags.NonPublic)?.Invoke(null, new object[] { System.Threading.CancellationToken.None });
        TMain.Assets.TransferCompletedAssets();
        Terraria.Lighting.Initialize();
        Terraria.Initializers.ScreenEffectInitializer.Load();
        Terraria.GameContent.Liquid.LiquidRenderer.LoadContent();

        var schemaType = typeof(TMain).Assembly.GetType("Terraria.LuminiteTickSchema");
        var buildSchema = schemaType.GetMethod("Build", BindingFlags.Static | BindingFlags.Public | BindingFlags.NonPublic);
        var setSchema = schemaType.GetMethod("SetCurrent", BindingFlags.Static | BindingFlags.Public | BindingFlags.NonPublic);
        setSchema.Invoke(null, new object[] { buildSchema.Invoke(null, null) });

        var ckType = typeof(TMain).Assembly.GetType("Terraria.LuminiteTickCheckpoint");
        var loadMethod = ckType.GetMethod("LoadBundle", BindingFlags.Static | BindingFlags.Public | BindingFlags.NonPublic);
        var restoreMethod = ckType.GetMethod("RestoreCaptured", BindingFlags.Static | BindingFlags.Public | BindingFlags.NonPublic);
        var doDraw = typeof(TMain).GetMethod("DoDraw", BindingFlags.Instance | BindingFlags.NonPublic | BindingFlags.Public);
        var bf = BindingFlags.Instance | BindingFlags.Public | BindingFlags.NonPublic;
        var seType = typeof(TMain).Assembly.GetType("Terraria.ModLoader.SceneEffectLoader+SceneEffectInstance");
        var seProp = typeof(Player).GetProperty("CurrentSceneEffect", bf);
        var gt = new GameTime(TimeSpan.FromSeconds(1.0), TimeSpan.FromSeconds(1.0 / 60.0));

        object GetMember(object o, string name) =>
            o.GetType().GetProperty(name, bf)?.GetValue(o) ?? o.GetType().GetField(name, bf)?.GetValue(o);

        void FixItem(Item it)
        {
            if (it != null && it.DamageType == null)
                it.DamageType = Terraria.ModLoader.DamageClass.Default;
        }

        var metaList = new List<Dictionary<string, object>>();

        foreach (var item in items)
        {
            try
            {
                var loaded = loadMethod.Invoke(null, new object[] { item.scenario });
                var captured = GetMember(loaded, "Captured");
                int w = (int)GetMember(captured, "Width");
                int h = (int)GetMember(captured, "Height");
                if (TMain.maxTilesX != w || TMain.maxTilesY != h || TMain.tile.Width == 0)
                {
                    TMain.maxTilesX = w;
                    TMain.maxTilesY = h;
                    TMain.tile = (Tilemap)Activator.CreateInstance(
                        typeof(Tilemap), bf, null, new object[] { (ushort)w, (ushort)h }, null);
                    WorldGen.setWorldSize();
                }
                restoreMethod.Invoke(null, new object[] { captured });
                TMain.sectionManager = new WorldSections(w / 200, h / 150);
                game.LoadBackground(0);
                game.LoadBackground(TMain.background);
                game.LoadTiles(5);
                for (int wait = 0; wait < 40; wait++)
                {
                    TMain.Assets.TransferCompletedAssets();
                    if (Terraria.GameContent.TextureAssets.Background[0].IsLoaded)
                        break;
                    System.Threading.Thread.Sleep(5);
                }
                for (int bi = 0; bi < TMain.backgroundWidth.Length; bi++)
                {
                    if (bi < Terraria.GameContent.TextureAssets.Background.Length
                        && Terraria.GameContent.TextureAssets.Background[bi]?.IsLoaded == true)
                    {
                        TMain.backgroundWidth[bi] = Terraria.GameContent.TextureAssets.Background[bi].Width();
                        TMain.backgroundHeight[bi] = Terraria.GameContent.TextureAssets.Background[bi].Height();
                    }
                    else
                    {
                        if (TMain.backgroundWidth[bi] <= 0) TMain.backgroundWidth[bi] = 1024;
                        if (TMain.backgroundHeight[bi] <= 0) TMain.backgroundHeight[bi] = 1024;
                    }
                }
                TMain.bgAlphaFrontLayer[0] = 1f;
                TMain.bgAlphaFarBackLayer[0] = 1f;

                var p = TMain.player[0];
                if (seType != null && seProp != null && seProp.GetValue(p) == null)
                    seProp.SetValue(p, Activator.CreateInstance(seType, true));
                foreach (var pl in TMain.player)
                {
                    if (pl == null) continue;
                    if (pl.inventory != null) foreach (var it in pl.inventory) FixItem(it);
                    if (pl.armor != null) foreach (var it in pl.armor) FixItem(it);
                    FixItem(pl.HeldItem);
                    FixItem(pl.lastVisualizedSelectedItem);
                }
                FixItem(TMain.mouseItem);

                float cx = item.cam_x ?? (float)Math.Floor(p.position.X + p.width * 0.5f - width * 0.5f);
                float cy = item.cam_y ?? (float)Math.Floor(p.position.Y + p.height * 0.5f - height * 0.5f);
                if (cx < 0) cx = 0;
                if (cy < 0) cy = 0;

                TMain.screenPosition = new Vector2(cx, cy);
                TMain.screenLastPosition = TMain.screenPosition;
                TMain.screenWidth = width;
                TMain.screenHeight = height;
                TMain.gameMenu = false;
                TMain.hideUI = true;
                TMain.myPlayer = 0;

                // Load visible tile & wall textures synchronously so trees/furniture never miss frame 0
                int tx0 = Math.Max(5, (int)(cx / 16f) - 8);
                int ty0 = Math.Max(5, (int)(cy / 16f) - 8);
                int tx1 = Math.Min(TMain.maxTilesX - 6, tx0 + width / 16 + 20);
                int ty1 = Math.Min(TMain.maxTilesY - 6, ty0 + height / 16 + 20);
                for (int tx = tx0; tx <= tx1; tx++)
                {
                    for (int ty = ty0; ty <= ty1; ty++)
                    {
                        var tile = TMain.tile[tx, ty];
                        if (tile.HasTile)
                        {
                            game.LoadTiles(tile.TileType);
                            if (tile.TileType != 5 && tile.TileType != 323 && tile.TileType != 72
                                && !TMain.tileFrameImportant[tile.TileType])
                                WorldGen.TileFrame(tx, ty, false, false);
                        }
                        if (tile.WallType > 0)
                            game.LoadWall(tile.WallType);
                    }
                }
                for (int wait = 0; wait < 60; wait++)
                {
                    TMain.Assets.TransferCompletedAssets();
                    System.Threading.Thread.Sleep(5);
                }

                Terraria.Lighting.Mode = Terraria.Graphics.Light.LightMode.Retro;
                Terraria.Lighting.Clear();
                Terraria.Lighting.GlobalBrightness = 1.2f;
                TMain.ColorOfTheSkies = TMain.dayTime ? new Color(132, 170, 248) : new Color(15, 22, 42);
                TMain.tileColor = TMain.dayTime ? Color.White : new Color(55, 65, 95);
                for (int li = 0; li < 8; li++)
                    Terraria.Lighting.LightTiles(tx0, tx1, ty0, ty1);

                for (int f = 0; f < 3; f++)
                {
                    TMain.screenPosition = new Vector2(cx, cy);
                    TMain.screenLastPosition = TMain.screenPosition;
                    TMain.screenWidth = width;
                    TMain.screenHeight = height;
                    TMain.gameMenu = false;
                    TMain.hideUI = true;
                    TMain.drawToScreen = true;
                    TMain.render = false;
                    TMain.renderNow = false;
                    TMain.renderCount = 0;
                    TMain.Assets.TransferCompletedAssets();
                    doDraw.Invoke(game, new object[] { gt });
                }

                var gd = game.GraphicsDevice;
                int bw = gd.PresentationParameters.BackBufferWidth;
                int bh = gd.PresentationParameters.BackBufferHeight;
                var pixels = new Color[bw * bh];
                gd.GetBackBufferData(pixels);
                using var tex = new Texture2D(gd, bw, bh);
                tex.SetData(pixels);
                Directory.CreateDirectory(Path.GetDirectoryName(Path.GetFullPath(item.out_png)));
                using var fs = File.Create(item.out_png);
                tex.SaveAsPng(fs, bw, bh);

                Console.WriteLine($"VisualOracle OK | {item.name} | {bw}x{bh} | cam=({cx:F1},{cy:F1}) -> {item.out_png}");
                metaList.Add(new Dictionary<string, object> {
                    ["name"] = item.name,
                    ["scenario"] = item.scenario,
                    ["ref_png"] = item.out_png,
                    ["width"] = bw,
                    ["height"] = bh,
                    ["cam_x"] = cx,
                    ["cam_y"] = cy,
                    ["day_time"] = TMain.dayTime,
                    ["time"] = TMain.time,
                    ["player_x"] = p.position.X,
                    ["player_y"] = p.position.Y,
                });
            }
            catch (Exception ex)
            {
                Console.Error.WriteLine($"VisualOracle FAIL | {item.name}: {ex.InnerException ?? ex}");
            }
        }

        if (!string.IsNullOrEmpty(metaOut))
        {
            Directory.CreateDirectory(Path.GetDirectoryName(Path.GetFullPath(metaOut)));
            File.WriteAllText(metaOut, JsonSerializer.Serialize(metaList, new JsonSerializerOptions { WriteIndented = true }));
        }
        return 0;
    }
}
