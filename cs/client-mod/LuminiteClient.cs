// luminite client-mod driver (out/client-mod only; not the live oracle).
//
// Runs an oracle tick tape inside the real, rendering tModLoader client and
// writes the same LSL1 state log as the oracle (LuminiteStateLog), so the
// client can be diffed against the oracle with scripts/statelog.py.
//
// Launch: dotnet tModLoader.dll -luminiteclient /abs/client.conf (plus the
// TERRARL_* autoplay environment that brings the client into a world).
// client.conf keys (flat key = value):
//   tape_conf      oracle-format tape conf (input, ticks, tape, statelog,
//                  rng_trace, player_update, calendar_date, ...)
//   warmup_frames  in-world frames before the scenario restore (default 60)
//   show_item_text 1: keep the client's Main.showItemText (default);
//                  0: false like the oracle repair
//   ignore_errors  Main.ignoreErrors during the tape (default 0, like full mode)
//   pin_clock      1 (default): DateTime.Now = calendar_date like 0080
//   reseed         0 (default) | 1: Main.rand = UnifiedRandom(reseed_base + tick)
//                  at the start of each tick's DoUpdateInWorld player update
//   reseed_base    int (default 0x4c554d)
//   shots          comma list of ticks to screenshot (backbuffer PAM)
//   exit_when_done 1 (default)
//
// Hooks are a ModSystem (autoloaded by the built-in ModLoader mod):
//   PreUpdateEntities  (Main.cs DoUpdate, before stars/clouds and
//                       DoUpdateInWorld): restore once after warmup, tick 0
//   PreUpdatePlayers   (DoUpdateInWorld, before Player.Update): apply the
//                       tape line, film control, mouse = target - screenPosition
//   end of DoUpdateInWorld (after the cameraLerp tail): capture the tick
// Main.Update calls OnUpdateBegin (one-line patch) for phase tags.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Globalization;
using System.IO;
using System.Reflection;
using System.Runtime.CompilerServices;
using System.Text;
using System.Text.Json;
using System.Threading;
using Microsoft.Xna.Framework;
using Microsoft.Xna.Framework.Graphics;
using Terraria.DataStructures;
using Terraria.GameContent;
using Terraria.ModLoader;
using Terraria.Utilities;

namespace Terraria;

internal static class LuminiteClient
{
	/* -luminiteclient CONF runs one tape; -luminitebatch LIST (one client.conf
	 * path per line) runs them in order in one launch (warm client): after a
	 * tape finishes, the driver resets its own state (ResetForNext) and
	 * returns to the warmup phase with the next conf. */
	static readonly Queue<string> Batch = LoadBatch();
	internal static string ConfPath = Program.LaunchParameters.TryGetValue("-luminiteclient", out string p) ? p : (Batch.Count > 0 ? Batch.Dequeue() : null);
	internal static bool Enabled => ConfPath != null;
	static Queue<string> LoadBatch()
	{
		var q = new Queue<string>();
		if (Program.LaunchParameters.TryGetValue("-luminitebatch", out string list))
			foreach (string line in File.ReadAllLines(list))
				if (line.Trim().Length > 0)
					q.Enqueue(line.Trim());
		return q;
	}
	/* Oracle side of the reseed flag (this build only): dotnet tModLoader.dll
	 * --luminite-tick tape ... -luminitereseed BASE reseeds Main.rand to
	 * UnifiedRandom(BASE + tick) at the same point the client does
	 * (PreUpdatePlayers inside DoUpdateInWorld). */
	internal static readonly string OracleReseed = Program.LaunchParameters.TryGetValue("-luminitereseed", out string rs) ? rs : null;
	internal static int OracleTick;
	internal static readonly bool Probe = Program.LaunchParameters.ContainsKey("-luminiteprobe");
	/* Oracle side (this build only), -luminiteclientloop 1: per tick, the two
	 * world-state effects of the client's frame loop the tape lacks:
	 *  - Liquid.cycles / curMaxLiquid from gfxQuality 1 (Main.DoUpdate, the
	 *    qaStyle block; the tape keeps the static defaults 10 / 0),
	 *  - on ticks 1, 5, 9, ... the SceneMetrics scan the client's lighting
	 *    engine runs at draw (LightingEngine.cs:81), with the client's
	 *    player-centred 1152x864 light area. */
	internal static readonly bool ClientLoop = Program.LaunchParameters.ContainsKey("-luminiteclientloop");

	/* -luminiteclientloop 2 adds the weather step of Main.DoUpdate the tape
	 * skips (Main.cs:14760 UpdateWindyDayState, 14821-14830 UpdateWeather
	 * once per tick at desiredWorldEventsUpdateRate 1), before the reseed as
	 * on the client. */
	static readonly MethodInfo WindyDay = typeof(Main).GetMethod("UpdateWindyDayState", BindingFlags.Instance | BindingFlags.NonPublic);
	static GameTime _oracleTime = new GameTime();

	internal static void OracleWeather(int tick)
	{
		if (!ClientLoop || tick <= 0 || Program.LaunchParameters["-luminiteclientloop"] != "2")
			return;
		WindyDay?.Invoke(Main.instance, null);
		_oracleTime = new GameTime(_oracleTime.TotalGameTime + TimeSpan.FromTicks(166667), TimeSpan.FromTicks(166667));
		Main.instance.UpdateWeather(_oracleTime, 0);
	}

	internal static void OracleClientLoop(int tick)
	{
		if (!ClientLoop || tick <= 0)
			return;
		float q = 1f;
		Liquid.cycles = (int)(17f - 10f * q);
		Liquid.curMaxLiquid = (int)((double)Liquid.maxLiquid * 0.25 + (double)Liquid.maxLiquid * 0.75 * (double)q);
		if (Main.Setting_UseReducedMaxLiquids)
			Liquid.curMaxLiquid = (int)(2500f + 2500f * q);
		if (tick % 4 != 1)
			return;
		Player lp = Main.player[Main.myPlayer];
		float sx = (int)(lp.Center.X - 1152 / 2), sy = (int)(lp.Center.Y - 864 / 2);
		int x0 = (int)Math.Floor(sx / 16f) - 1, x1 = (int)Math.Floor((sx + 1152) / 16f) + 2;
		int y0 = (int)Math.Floor(sy / 16f) - 1, y1 = (int)Math.Floor((sy + 864) / 16f) + 2;
		var area = new Rectangle(x0, y0, x1 - x0, y1 - y0);
		area.Inflate(28, 28);
		Main.SceneMetrics.ScanAndExportToMain(new SceneMetricsScanSettings {
			VisualScanArea = area,
			BiomeScanCenterPositionInWorld = lp.Center,
			ScanOreFinderData = lp.accOreFinder
		});
		LuminiteStateLog.Active?.Event("clientloop", "tick " + tick + " scene scan " + area);
	}

	/* -luminiteprobe: log the local player's floor tiles and movement state
	 * before and after Player.Update on ticks 1-3 (both runners). */
	internal static void ProbeNow(string when, int tick)
	{
		if (!Probe || tick < 1 || tick > 3 || LuminiteStateLog.Active == null)
			return;
		Player p = Main.player[Main.myPlayer];
		int x = (int)((p.position.X + p.width / 2) / 16f), y = (int)((p.position.Y + p.height) / 16f);
		var sb = new StringBuilder(when + " tick " + tick + " pos " + p.position.X.ToString("R", CultureInfo.InvariantCulture) + "," + p.position.Y.ToString("R", CultureInfo.InvariantCulture)
			+ " vel " + p.velocity.X.ToString("R", CultureInfo.InvariantCulture) + "," + p.velocity.Y.ToString("R", CultureInfo.InvariantCulture)
			+ " grappling0 " + p.grappling[0] + " wet " + p.wet + " cart " + (p.mount?.Cart) + " gravDir " + p.gravDir + " touched " + p.TouchedTiles?.Count
			+ " tileSolid379 " + Main.tileSolid[379] + " feet " + x + "," + y + ":");
		for (int dx = -1; dx <= 1; dx++) {
			Tile t = Main.tile[x + dx, y];
			sb.Append(" [" + (x + dx) + " type " + t.type + " active " + t.active() + " nactive " + t.nactive() + " slope " + t.slope() + " half " + t.halfBrick() + " solid " + Main.tileSolid[t.type] + "]");
		}
		LuminiteStateLog.Active.Event("probe", sb.ToString());
	}

	internal static void OracleReseedNow()
	{
		if (OracleReseed == null || OracleTick <= 0 || Main.rand == null)
			return;
		var fresh = new UnifiedRandom(int.Parse(OracleReseed, CultureInfo.InvariantCulture) + OracleTick);
		CopyRand(fresh, Main.rand);
		LuminiteStateLog.Active?.Event("reseed", "tick " + OracleTick + " seed " + (int.Parse(OracleReseed, CultureInfo.InvariantCulture) + OracleTick));
	}

	enum Phase { Boot, Warmup, Running, Done }
	static Phase _phase = Phase.Boot;
	static int _warmFrames;
	static int _warmupFrames = 60;
	static bool _showItemText = true;
	static bool _ignoreErrors;
	static bool _pinClock = true;
	static bool _reseed;
	static int _reseedBase = 0x4c554d;
	static bool _exitWhenDone = true;
	static readonly HashSet<int> Shots = new HashSet<int>();
	internal static string[] StackSites = Array.Empty<string>();
	static string _extraDebug = "";
	static int _stacks;
	static bool _shotPending;
	static int _shotTick;

	static LuminiteTickOracle.CommandConfig _config;
	static Dictionary<string, string> _extra;
	static LuminiteTickTape.ActionLine[] _actions;
	static int _ticks;
	static int _done;          // ticks completed
	internal static int Done => _done;
	static bool _inTick;
	static LuminiteStateLog _log;
	static ClientRand _rand;
	static string _outDir;
	static Stopwatch _sw;
	static long _updates, _updatesInWorld, _framesNoTick, _draws;
	static int _mainThread;
	static long _drawsBefore;
	static int _firstChance;
	static string _tag = "pre";
	internal static string Tag => _tag;
	static Vector2 _lastScreen = new Vector2(float.NaN, float.NaN);

	internal static void OnUpdateBegin(Main game)
	{
		if (!Enabled)
			return;
		_updates++;
		_tag = "pre";
		if (_phase == Phase.Boot) {
			_phase = Phase.Warmup;
			_mainThread = Environment.CurrentManagedThreadId;
			ReadClientConf();
			game.InactiveSleepTime = TimeSpan.Zero;
			Microsoft.Xna.Framework.LuminiteClientPins.FixedStep = true;
			Microsoft.Xna.Framework.LuminiteClientPins.Focus = true;
			Main.OnPostDraw += OnPostDraw;
			Console.WriteLine("[luminite-client] conf " + ConfPath + " tape_conf " + _config.ConfPath + " out " + _outDir);
		}
		Main.qaStyle = 1;
		if (Main.gameMenu)
			return;
		_updatesInWorld++;
		/* The window is created at the bench size (FNA DefaultBackBuffer
		 * patch); Main.SetDisplayMode sees no change, so set screenWidth. */
		int w = game.GraphicsDevice.PresentationParameters.BackBufferWidth, h = game.GraphicsDevice.PresentationParameters.BackBufferHeight;
		if (Main.screenWidth != w || Main.screenHeight != h) {
			Main.screenWidth = w; Main.screenHeight = h;
			Main.PendingResolutionWidth = w; Main.PendingResolutionHeight = h;
			Terraria.GameInput.PlayerInput.CacheOriginalScreenDimensions();
		}
	}

	static void ReadClientConf()
	{
		var kv = ParseFlat(File.ReadAllText(ConfPath));
		_kvRaw = kv;
		string tapeConf = kv["tape_conf"];
		_warmupFrames = GetInt(kv, "warmup_frames", 60);
		_showItemText = GetInt(kv, "show_item_text", 1) != 0;
		_ignoreErrors = GetInt(kv, "ignore_errors", 0) != 0;
		_pinClock = GetInt(kv, "pin_clock", 1) != 0;
		_reseed = GetInt(kv, "reseed", 0) != 0;
		_reseedBase = GetInt(kv, "reseed_base", 0x4c554d);
		_exitWhenDone = GetInt(kv, "exit_when_done", 1) != 0;
		if (kv.TryGetValue("shots", out string shots) && shots.Length > 0)
			foreach (string s in shots.Split(','))
				Shots.Add(int.Parse(s.Trim(), CultureInfo.InvariantCulture));
		if (kv.TryGetValue("debug", out string dbg))
			_extraDebug = dbg;
		if (kv.TryGetValue("stack_sites", out string ss) && ss.Length > 0)
			StackSites = ss.Split(',');
		byte[] raw = File.ReadAllBytes(tapeConf);
		_outDir = Path.GetDirectoryName(ConfPath);
		_config = LuminiteTickOracle.ParseConfig(tapeConf, raw, _outDir, "tape");
		LuminiteTickOracle.SetConfigForClient(_config);
		_extra = LuminiteTickTape.ParseExtra(raw);
	}

	static Dictionary<string, string> ParseFlat(string text)
	{
		var d = new Dictionary<string, string>(StringComparer.Ordinal);
		foreach (string line in text.Split('\n')) {
			string t = line.Trim();
			if (t.Length == 0 || t[0] == '#') continue;
			int eq = t.IndexOf('=');
			if (eq < 0) continue;
			d[t.Substring(0, eq).Trim()] = t.Substring(eq + 1).Trim();
		}
		return d;
	}

	static int GetInt(Dictionary<string, string> d, string k, int def)
	{
		if (!d.TryGetValue(k, out string v) || v.Length == 0) return def;
		if (v.StartsWith("0x", StringComparison.OrdinalIgnoreCase))
			return int.Parse(v.Substring(2), NumberStyles.HexNumber, CultureInfo.InvariantCulture);
		return int.Parse(v, CultureInfo.InvariantCulture);
	}

	// ---- PreUpdateEntities: warmup, then restore and tick 0 -------------
	internal static void PreUpdateEntities()
	{
		_tag = "ent";
		if (_phase != Phase.Warmup || Main.gameMenu)
			return;
		if (++_warmFrames < _warmupFrames)
			return;
		StartTape();
	}

	static void StartTape()
	{
		string statelogDir = Abs("statelog");
		if (statelogDir == null)
			Fail("tape_conf needs statelog");
		_ticks = int.Parse(_extra["ticks"], CultureInfo.InvariantCulture);
		string tape = Abs("tape");
		if (_extra.TryGetValue("player_update", out string pu) && pu != "full")
			Fail("the client always runs the full Player.Update; tape_conf player_update must be full");
		LuminiteTickTape.FullUpdate = true;
		_actions = LuminiteTickTape.LoadActions(tape, _ticks);
		LuminiteTickHarness.FilmQuickKeys = Array.Exists(_actions, a => a.QuickHeal || a.QuickMana || a.QuickBuff || a.Mount || a.Throw);

		var schema = LuminiteTickSchema.Build();
		LuminiteTickSchema.SetCurrent(schema);
		typeof(LuminiteTickOracle).GetProperty("SchemaSha256", BindingFlags.Static | BindingFlags.NonPublic | BindingFlags.Public)
			.GetSetMethod(nonPublic: true).Invoke(null, new object[] { schema.Sha256 });
		if (_pinClock)
			LuminiteTickClock.Pin(_config.CalendarDate);
		/* 0085 (LuminiteTickHarness.BeginTape): StartHardmode's smCallBack on
		 * the game thread at the trigger, the oracle's schedule. Queued on the
		 * thread pool it draws genRand while the game thread ticks (the
		 * recording would depend on thread timing) and writes the genRand
		 * trace from two threads (fk-wof-musket aborted in StreamWriter). */
		LuminiteTickHarness.SyncHardmode = true;
		/* 0119: film_double_tap = 1 runs the cardinal double-tap and hold-down
		 * step for the film-controlled player (Player.cs 20542). */
		LuminiteTickHarness.FilmDoubleTap = LuminiteTickTape.OptionalInt(_extra, "film_double_tap", 0) != 0;
		/* 0099/0112 arena tapes: the oracle's own statics and code
		 * (LuminiteTickTape tape start). ArenaStart runs after the restore,
		 * ArenaFenceClamp and ArenaDespawn after each tick's DoUpdateInWorld
		 * (PostUpdateEverything), and the arena.spawns / arena.tile_updates
		 * hooks (NPC.cs, Main.cs) read the same statics. */
		LuminiteTickTape.ArenaOn = LuminiteTickTape.OptionalInt(_extra, "arena", 0) != 0;
		LuminiteTickTape.ArenaFence = LuminiteTickTape.OptionalInt(_extra, "arena.fence", 0);
		LuminiteTickTape.ArenaFenceX = LuminiteTickTape.OptionalInt(_extra, "arena.fence_x", 0);
		LuminiteTickTape.ArenaBattle = LuminiteTickTape.OptionalInt(_extra, "arena.battle", 0) != 0;
		LuminiteTickTape.ArenaTileUpdatesOff = LuminiteTickTape.OptionalInt(_extra, "arena.tile_updates", 1) == 0;
		LuminiteTickTape.ArenaLiquidOff = LuminiteTickTape.OptionalInt(_extra, "arena.liquid", 1) == 0;
		LuminiteTickTape.ArenaSpawnsOff = LuminiteTickTape.OptionalInt(_extra, "arena.spawns", 1) == 0;

		var repairs = new List<string>();
		Vector2 screenBefore = Main.screenPosition;
		var saved = SnapshotStatics(schema);
		/* A client's Main.tile is allocated once at the largest world size
		 * (Main.cs:1258, 8401x2401) and indexed id = y + x * Tilemap.Height;
		 * the checkpoint restore and the state log index with the world height
		 * (LuminiteTickCheckpoint.RestoreTiles). Give the client a world-sized
		 * Tilemap so both agree; tile values are unaffected. */
		repairs.Add("Main.tile was " + Main.tile.Width + "x" + Main.tile.Height + " for a " + Main.maxTilesX + "x" + Main.maxTilesY + " world; reallocated world-sized before the restore");
		Main.tile = new Tilemap((ushort)Main.maxTilesX, (ushort)Main.maxTilesY);
		repairs.Add(FreshClientState());
		LuminiteTickTape.RestoreCheckpoint(_config.InputPath);
		KeepClientStatics(saved, repairs);
		PinClientIdentity(repairs);
		/* 0099: as the oracle, after the restore and identity, before the reseed. */
		ArenaStart.Invoke(null, null);
		/* 0103: main.rand_seed reseeds Main.rand after the restore. */
		if (_config.MainRandSeed.HasValue) {
			Main.rand = new UnifiedRandom(_config.MainRandSeed.Value);
			repairs.Add("0103 main.rand_seed " + _config.MainRandSeed.Value.ToString(CultureInfo.InvariantCulture) + ": Main.rand reseeded after the restore");
		}
		/* 0083 client frame, the same state LuminiteClientFrame.Start gives the
		 * oracle: settings, camera (DoDraw_UpdateCameraPosition's formula), all
		 * sections framed, the lighting engine at ExportMetrics so the scene
		 * scan runs in the restore frame's draw and after ticks 4, 8, ... */
		Main.qaStyle = 1;
		Main.gfxQuality = 1f;
		Main.WaveQuality = 3;
		Main.UseHeatDistortion = true;
		Main.UseStormEffects = true;
		Main.showItemText = true;
		{
			Player lp = Main.player[Main.myPlayer];
			Main.screenPosition = new Vector2((int)(lp.position.X + lp.width * 0.5f - Main.screenWidth / 2), (int)(lp.position.Y + lp.height - 21 - Main.screenHeight / 2 + lp.gfxOffY));
			Main.screenLastPosition = Main.screenPosition;
			/* The render targets' scene positions as a running client keeps them
			 * (the renderCount 3/2/0/1 branches refresh them every 4 frames,
			 * Main.cs 53494-53520): at the camera. Left at the bootstrap world's
			 * camera, the first draw's catch-up (Main.cs 53537-53566) re-renders
			 * water and steps Main.liquidAlpha once more than the oracle. */
			Vector2 scene = Main.screenPosition - new Vector2(Main.offScreenRange, Main.offScreenRange);
			Main.sceneTilePos = Main.sceneTile2Pos = Main.sceneBackgroundPos = Main.sceneWallPos = Main.sceneWaterPos = scene;
			repairs.Add("scene positions (sceneTilePos, sceneTile2Pos, sceneBackgroundPos, sceneWallPos, sceneWaterPos) at the restored camera: "
				+ scene.X.ToString(CultureInfo.InvariantCulture) + "," + scene.Y.ToString(CultureInfo.InvariantCulture));
		}
		Main.sectionManager = LuminiteClientFrame.FramedSections();
		/* Strip 0088: the tape generators' fixed seeds (ambient wind, light scanner,
		 * light maps), as LuminiteTickTape applies them after its restore. */
		{
			MethodInfo seed = typeof(LuminiteTickHarness).GetMethod("SeedTapeGenerators", BindingFlags.Static | BindingFlags.NonPublic | BindingFlags.Public);
			if (seed == null)
				Fail("0088 LuminiteTickHarness.SeedTapeGenerators is missing");
			seed.Invoke(null, new object[] { true });
			FieldInfo rep = typeof(LuminiteTickHarness).GetField("SeedRepair", BindingFlags.Static | BindingFlags.NonPublic | BindingFlags.Public);
			repairs.Add((string)rep?.GetValue(null) ?? "0088 seeds");
		}
		LuminiteClientFrame.BeginStreams();
		/* Strip 0090: Main.GlobalTimeWrappedHourly counts from the tape start,
		 * as the oracle's frame clock does: the next DoUpdate (tick 1) is 1/60 s. */
		_clockArm = true;
		repairs.Add(LuminiteClientFrame.WorldLoadStatics());
		repairs.Add(LuminiteClientFrame.PinOutsideSchema());
		{
			FieldInfo eng = typeof(Lighting).GetField("_activeEngine", BindingFlags.Static | BindingFlags.NonPublic);
			object engine = eng?.GetValue(null);
			FieldInfo st = engine?.GetType().GetField("_state", BindingFlags.Instance | BindingFlags.NonPublic);
			if (st == null)
				Fail("lighting engine " + (engine?.GetType().Name ?? "null") + " has no _state");
			st.SetValue(engine, Enum.ToObject(st.FieldType, 1));
		}
		repairs.Add("0083 client frame: qaStyle 1, WaveQuality 3, heat and storm on, showItemText on; screenPosition "
			+ Main.screenPosition.X.ToString(CultureInfo.InvariantCulture) + "," + Main.screenPosition.Y.ToString(CultureInfo.InvariantCulture)
			+ " (camera formula); all sections loaded and framed; LightingEngine state ExportMetrics before the restore frame's draw");
		repairs.Add(PreloadTextures());
		Directory.CreateDirectory(statelogDir);
		bool rngTrace = LuminiteTickTape.OptionalInt(_extra, "rng_trace", 0) != 0;
		_log = new LuminiteStateLog(statelogDir, LuminiteTickTape.OptionalInt(_extra, "statelog_cold_period", 256),
			LuminiteTickTape.OptionalInt(_extra, "statelog_hot_limit", 65536), rngTrace,
			LuminiteTickTape.OptionalInt(_extra, "statelog_threads", 8));
		LuminiteStateLog.Active = _log;
		_log.Event("tape", "input=" + _config.InputPath + " tape=" + (tape ?? "") + " ticks=" + _ticks.ToString(CultureInfo.InvariantCulture) + " player_update=full client=1");
		_log.Event("client", Describe(screenBefore));
		foreach (string r in repairs)
			_log.Event("repair", r);
		_rand = new ClientRand(null);
		CopyRand(Main.rand, _rand);
		_cos = new ClientRand("cos");
		CopyRand(new UnifiedRandom(LuminiteClientFrame.CosmeticSeed), _cos);
		_anim = new ClientRand("anim");
		CopyRand(new UnifiedRandom(LuminiteClientFrame.AnimSeed), _anim);
		_cage = new ClientRand("cage");
		CopyRand(new UnifiedRandom(CageSeed), _cage);
		_aud = new ClientRand("aud");
		CopyRand(new UnifiedRandom(AudSeed), _aud);
		/* Cloud.rand (Cloud.cs 24) is a static new UnifiedRandom(), seeded from
		 * the clock: cloud sizes, places and kills, and so how many
		 * Cloud.addCloud calls roll CloudLoader.ChooseCloud on Main.rand (the
		 * cosmetic stream; 200-212 calls in tick 1 across runs), varied run to
		 * run. Seeded here like the other client streams. */
		FieldInfo cloudRand = typeof(Cloud).GetField("rand", BindingFlags.Static | BindingFlags.NonPublic);
		if (cloudRand == null)
			Fail("Cloud.rand is missing");
		cloudRand.SetValue(null, new UnifiedRandom(CloudSeed));
		/* Two more clock-seeded draw randoms: TileDrawing._rand (TileDrawing.cs
		 * 151; liquid drips, torch and campfire emitters, so the draw-born gore
		 * and dust came and went run to run) and HitTile.rand (HitTile.cs 78;
		 * crack styles). */
		FieldInfo tileRand = typeof(Terraria.GameContent.Drawing.TileDrawing).GetField("_rand", BindingFlags.Instance | BindingFlags.NonPublic);
		FieldInfo hitRand = typeof(HitTile).GetField("rand", BindingFlags.Static | BindingFlags.NonPublic);
		if (tileRand == null || hitRand == null)
			Fail("TileDrawing._rand or HitTile.rand is missing");
		tileRand.SetValue(Main.instance.TilesRenderer, new UnifiedRandom(TileDrawSeed));
		hitRand.SetValue(null, new UnifiedRandom(HitTileSeed));
		Main.rand = _rand;
		Capture();
		/* The oracle's tick is its client frame's DoUpdate part
		 * (LuminiteClientFrame.BeforeTick: clocks, animations, clouds,
		 * weather, UpdateWorldPreparationState) and then DoUpdateInWorld, from
		 * tick 1 on. This frame's DoUpdate part ran before the restore
		 * (PreUpdateEntities comes after it), so tick 1 must be the next
		 * frame's DoUpdateInWorld, not this one's. A scenario checkpoint
		 * restores _worldPreparationState AwaitingData, which skips this
		 * frame's DoUpdateInWorld; a mid-run checkpoint restores Ready. Hold it
		 * at AwaitingData after the tick-0 capture: the next DoUpdate's
		 * UpdateWorldPreparationState sets Ready (Main.cs 3502-3505) before
		 * tick 1, as the oracle's BeforeTick(1) does. */
		{
			FieldInfo wps = typeof(Main).GetField("_worldPreparationState", BindingFlags.Static | BindingFlags.NonPublic);
			if (wps == null)
				Fail("Main._worldPreparationState is missing");
			object st = wps.GetValue(null);
			if (Convert.ToInt32(st) != 0) {
				wps.SetValue(null, Enum.ToObject(wps.FieldType, 0));
				_log.Event("repair", "restore frame: Main._worldPreparationState " + st + " held at AwaitingData after the tick-0 capture, so tick 1 is the next frame's DoUpdateInWorld");
			}
		}
		_done = 0;
		_log.BeginTick(1);
		LuminiteGenRandTrace.BeginTick(1, _config);
		AppDomain.CurrentDomain.FirstChanceException += OnFirstChance;
		if (_extraDebug.Contains("lock")) {
			MethodInfo m = typeof(Player).GetMethod("LockGamepadTileInteractions");
			MonoModHooks.Add(m, (Action<Action<Player>, Player>)((orig, self) => {
				_log?.Event("stack", "LockGamepadTileInteractions <- " + new StackTrace(1, true).ToString().Replace("\n", " | "));
				orig(self);
			}));
		}
		/* debug = water: the first draws of the tape (ticks 0-3): Main.DoDraw's
		 * renderNow, renderCount and drawToScreen on entry, and each
		 * DrawWaters call with its stack (event "water"). */
		if (_extraDebug.Contains("water")) {
			const BindingFlags IN = BindingFlags.Instance | BindingFlags.NonPublic | BindingFlags.Public;
			MethodInfo doDraw = typeof(Main).GetMethod("DoDraw", IN);
			MethodInfo drawWaters = typeof(Main).GetMethod("DrawWaters", IN);
			if (doDraw == null || drawWaters == null)
				Fail("debug water: Main.DoDraw or Main.DrawWaters is missing");
			MonoModHooks.Add(doDraw, (Action<Action<Main, GameTime>, Main, GameTime>)((orig, self, gt) => {
				if (_phase == Phase.Running && _done <= 3)
					_log?.Event("water", "DoDraw enter after tick " + _done + " renderNow " + Main.renderNow + " renderCount " + Main.renderCount + " drawToScreen " + Main.drawToScreen
						+ " liquidAlpha[0] " + Main.liquidAlpha[0].ToString("R", CultureInfo.InvariantCulture) + " waterStyle " + Main.waterStyle);
				orig(self, gt);
			}));
			MonoModHooks.Add(drawWaters, (Action<Action<Main, bool>, Main, bool>)((orig, self, bg) => {
				float before = Main.liquidAlpha[0];
				orig(self, bg);
				if (_phase == Phase.Running && _done <= 3)
					_log?.Event("water", "DrawWaters(isBackground " + bg + ") after tick " + _done + " renderNow " + Main.renderNow + " renderCount " + Main.renderCount
						+ " liquidAlpha[0] " + before.ToString("R", CultureInfo.InvariantCulture) + " -> " + Main.liquidAlpha[0].ToString("R", CultureInfo.InvariantCulture)
						+ " <- " + new StackTrace(1, true).ToString().Replace("\n", " | "));
			}));
		}
		/* debug = itemrot: every Main.DrawProjDirect that changes
		 * Main.player[proj.owner].itemRotation in the draws after ticks 1-80,
		 * with the value before and after and the caller stack (event
		 * "itemrot"). */
		if (_extraDebug.Contains("itemrot")) {
			/* itemrot_in: every DrawProjDirect's inputs in the draws after ticks
			 * itemrot_from..itemrot_to (client.conf, default 51-53); DrawProj(i)
			 * calls are logged as "itemrot_drawproj". */
			_itemRotFrom = GetInt(_kvRaw, "itemrot_from", 51);
			_itemRotTo = GetInt(_kvRaw, "itemrot_to", 53);
			MethodInfo dps = typeof(Main).GetMethod("DrawProjectiles", BindingFlags.Instance | BindingFlags.NonPublic | BindingFlags.Public);
			if (dps != null)
				MonoModHooks.Add(dps, (Action<Action<Main>, Main>)((orig, self) => {
					if (_phase == Phase.Running && _done >= _itemRotFrom && _done <= _itemRotTo) {
						var sb = new StringBuilder();
						for (int k = 0; k < Main.maxProjectiles; k++) {
							Projectile q = Main.projectile[k];
							if (q.active && q.owner == Main.myPlayer)
								sb.Append(" proj " + k + " type " + q.type + " hide " + q.hide + " heldProj " + (Main.player[q.owner].heldProj == k) + ";");
						}
						_log?.Event("itemrot_drawprojectiles", "after tick " + _done + sb);
					}
					orig(self);
				}));
			MethodInfo dp = typeof(Main).GetMethod("DrawProj", BindingFlags.Instance | BindingFlags.Public, null, new[] { typeof(int) }, null);
			if (dp != null)
				MonoModHooks.Add(dp, (Action<Action<Main, int>, Main, int>)((orig, self, i) => {
					if (_phase == Phase.Running && _done >= _itemRotFrom && _done <= _itemRotTo)
						_log?.Event("itemrot_drawproj", "after tick " + _done + " DrawProj(" + i + ") type " + Main.projectile[i].type + " hide " + Main.projectile[i].hide);
					orig(self, i);
				}));
			MethodInfo dpd = typeof(Main).GetMethod("DrawProjDirect", BindingFlags.Instance | BindingFlags.Public);
			if (dpd == null)
				Fail("debug itemrot: Main.DrawProjDirect is missing");
			MonoModHooks.Add(dpd, (Action<Action<Main, Projectile>, Main, Projectile>)((orig, self, proj) => {
				bool on = _phase == Phase.Running && _done <= 80 && proj.owner >= 0 && proj.owner < Main.maxPlayers;
				float before = on ? Main.player[proj.owner].itemRotation : 0f;
				if (on && _done >= _itemRotFrom && _done <= _itemRotTo) {
					Player o = Main.player[proj.owner];
					_log?.Event("itemrot_in", "after tick " + _done + " proj " + proj.whoAmI + " type " + proj.type
						+ " caller " + new StackFrame(2).GetMethod()?.Name
						+ " owner pos " + R(o.position.X) + "," + R(o.position.Y) + " MountedCenter " + R(o.MountedCenter.X) + "," + R(o.MountedCenter.Y)
						+ " gfxOffY " + R(o.gfxOffY) + " direction " + o.direction + " mount " + o.mount.Active + " itemRotation " + R(o.itemRotation)
						+ " | proj pos " + R(proj.position.X) + "," + R(proj.position.Y) + " Center " + R(proj.Center.X) + "," + R(proj.Center.Y)
						+ " hide " + proj.hide + " counterweight " + proj.counterweight + " gfxOffY " + R(proj.gfxOffY));
				}
				orig(self, proj);
				if (on && Main.player[proj.owner].itemRotation != before)
					_log?.Event("itemrot", "after tick " + _done + " proj " + proj.whoAmI + " type " + proj.type + " aiStyle " + proj.aiStyle
						+ " itemRotation " + R(before) + " -> " + R(Main.player[proj.owner].itemRotation) + " heldProj " + Main.player[proj.owner].heldProj
						+ " <- " + new StackTrace(1, true).ToString().Replace("\n", " | "));
			}));
		}
		/* debug = dustwatch: dust slot dustwatch (client.conf) in the draws after
		 * ticks dustwatch_from..dustwatch_to: DrawDust's inputs for its kill
		 * decision (screen-rect test, Lighting.GetColor at the dust's tile,
		 * GetAlpha) before Main.DrawDust, and its active flag after (event
		 * "dustwatch"). */
		if (_extraDebug.Contains("dustwatch")) {
			int slot = GetInt(_kvRaw, "dustwatch", -1);
			int from = GetInt(_kvRaw, "dustwatch_from", 154), to = GetInt(_kvRaw, "dustwatch_to", 159);
			/* dustwatch_type = T: every active dust of type T instead of one slot. */
			int wtype = GetInt(_kvRaw, "dustwatch_type", -1);
			MethodInfo dd = typeof(Main).GetMethod("DrawDust", BindingFlags.Instance | BindingFlags.NonPublic | BindingFlags.Public);
			if (dd == null)
				Fail("debug dustwatch: Main.DrawDust is missing");
			MonoModHooks.Add(dd, (Action<Action<Main>, Main>)((orig, self) => {
				bool on = _phase == Phase.Running && ((slot >= 0 && slot < Main.maxDust) || wtype >= 0) && _done >= from && _done <= to;
				for (int k = 0; on && k < Main.maxDust; k++) {
					if (wtype >= 0 ? !(Main.dust[k].active && Main.dust[k].type == wtype) : k != slot)
						continue;
					Dust d = Main.dust[k];
					var rect = new Rectangle((int)Main.screenPosition.X - 1000, (int)Main.screenPosition.Y - 1050, Main.screenWidth + 2000, Main.screenHeight + 2100);
					bool inRect = new Rectangle((int)d.position.X, (int)d.position.Y, 4, 4).Intersects(rect);
					int tx = (int)((double)d.position.X + 4.0) / 16, ty = (int)((double)d.position.Y + 4.0) / 16;
					Color c = Lighting.GetColor(tx, ty);
					Color a = d.active ? d.GetAlpha(c) : c;
					_log?.Event("dustwatch", "draw after tick " + _done + " dust " + k + " active " + d.active + " type " + d.type
						+ " position " + R(d.position.X) + "," + R(d.position.Y) + " scale " + R(d.scale) + " alpha " + d.alpha
						+ " fadeIn " + R(d.fadeIn) + " noLight " + d.noLight + " screen " + R(Main.screenPosition.X) + "," + R(Main.screenPosition.Y)
						+ " " + Main.screenWidth + "x" + Main.screenHeight + " inRect " + inRect + " tile " + tx + "," + ty
						+ " GetColor " + c.R + "," + c.G + "," + c.B + " GetAlpha " + a.R + "," + a.G + "," + a.B + "," + a.A + " black " + (a == Color.Black));
				}
				orig(self);
				if (on && wtype < 0)
					_log?.Event("dustwatch", "after DrawDust after tick " + _done + " dust " + slot + " active " + Main.dust[slot].active);
			}));
		}
		/* debug = dustspawn: Dust.NewDust calls that return slot dustspawn_slot
		 * in tick dustspawn_tick (client.conf), with their arguments and the
		 * caller stack (event "dustspawn"). */
		if (_extraDebug.Contains("dustspawn")) {
			int dsSlot = GetInt(_kvRaw, "dustspawn_slot", -1), dsTick = GetInt(_kvRaw, "dustspawn_tick", -1);
			MethodInfo nd = typeof(Dust).GetMethod("NewDust", BindingFlags.Static | BindingFlags.Public);
			if (nd == null)
				Fail("debug dustspawn: Dust.NewDust is missing");
			MonoModHooks.Add(nd, (Func<Func<Vector2, int, int, int, float, float, int, Color, float, int>, Vector2, int, int, int, float, float, int, Color, float, int>)
				((orig, pos, w, h, type, sx, sy, alpha, col, scale) => {
					int r = orig(pos, w, h, type, sx, sy, alpha, col, scale);
					if (_phase == Phase.Running && dsSlot < 0 && _done + 1 == dsTick) {
						/* dustspawn_slot unset: every NewDust in the tick, with its three
						 * nearest callers. */
						var st = new StackTrace(1, false);
						var sb = new StringBuilder();
						for (int k = 0; k < st.FrameCount && k < 3; k++) {
							MethodBase m = st.GetFrame(k)?.GetMethod();
							sb.Append(m?.DeclaringType?.Name + "." + m?.Name + " ");
						}
						_log?.Event("dustspawn", "[" + Tag + "] dust " + r + " type " + type + " Position " + R(pos.X) + "," + R(pos.Y) + " size " + w + "x" + h + " <- " + sb);
					}
					if (_phase == Phase.Running && r == dsSlot && (_done + 1 == dsTick || _done == dsTick))
						_log?.Event("dustspawn", "done " + _done + " [" + Tag + "] dust " + r + " type " + type + " Position " + R(pos.X) + "," + R(pos.Y) + " size " + w + "x" + h
							+ " speed " + R(sx) + "," + R(sy) + " alpha " + alpha + " scale " + R(scale) + " -> position " + R(Main.dust[r].position.X) + "," + R(Main.dust[r].position.Y)
							+ " <- " + new StackTrace(1, true).ToString().Replace("\n", " | "));
					return r;
				}));
		}
		/* debug = dragon: Projectile.AI_121_StardustDragon's inputs and result
		 * for the body segments in ticks 1-8 (event "dragon"). */
		if (_extraDebug.Contains("dragon")) {
			MethodInfo ai = typeof(Projectile).GetMethod("AI_121_StardustDragon", BindingFlags.Instance | BindingFlags.NonPublic);
			if (ai == null)
				Fail("debug dragon: Projectile.AI_121_StardustDragon is missing");
			MonoModHooks.Add(ai, (Action<Action<Projectile>, Projectile>)((orig, self) => {
				bool on = _phase == Phase.Running && _done < 8 && self.type != 625;
				string pre = "";
				if (on) {
					int h = Projectile.GetByUUID(self.owner, (int)self.ai[0]);
					Projectile hp = h >= 0 && h < Main.maxProjectiles ? Main.projectile[h] : null;
					pre = "tick " + (_done + 1) + " proj " + self.whoAmI + " type " + self.type + " ai0 " + R(self.ai[0]) + " rot " + R(self.rotation) + " center " + R(self.Center.X) + "," + R(self.Center.Y)
						+ " head " + h + (hp == null ? "" : " headRot " + R(hp.rotation) + " headCenter " + R(hp.Center.X) + "," + R(hp.Center.Y) + " headScale " + R(hp.scale));
				}
				orig(self);
				if (on)
					_log?.Event("dragon", pre + " -> rot " + R(self.rotation) + " center " + R(self.Center.X) + "," + R(self.Center.Y));
			}));
		}
		_sw = Stopwatch.StartNew();
		_phase = Phase.Running;
		/* the rest of this frame is cosmetic (PreUpdateEntities onward, up to DoUpdateInWorld) */
		Main.rand = _cos;
		Console.WriteLine("[luminite-client] restored " + _config.InputPath + "; running " + _ticks + " ticks");
	}

	/* The checkpoint was captured on a dedicated boot, so static fields that
	 * only a client fills (texture sizes such as Main.backgroundWidth,
	 * Main.ChromaPainter) come back empty and the draw or update crashes.
	 * Snapshot every static schema field before the restore; afterwards,
	 * where the checkpoint value is empty (null, or an array of defaults)
	 * and the client's was not, put the client's value back and report it
	 * (event "client_static"). */
	static readonly string[] Sections = { "world_globals", "generation_globals", "collections", "work" };

	static List<(FieldInfo f, string path, object v)> SnapshotStatics(LuminiteTickSchema schema)
	{
		var list = new List<(FieldInfo, string, object)>();
		var seen = new HashSet<FieldInfo>();
		foreach (string sec in Sections)
			foreach (LuminiteSchemaField sf in schema.IncludesForSection(sec)) {
				FieldInfo f = sf.RuntimeField;
				if (f == null || !f.IsStatic || !seen.Add(f))
					continue;
				object v = f.GetValue(null);
				if (v is Array a)
					v = a.Clone();
				list.Add((f, sf.Path, v));
			}
		return list;
	}

	static bool IsEmpty(object v)
	{
		if (v == null)
			return true;
		if (v is Array a) {
			if (a.Length == 0)
				return false;
			Type et = a.GetType().GetElementType();
			object def = et.IsValueType ? Activator.CreateInstance(et) : null;
			foreach (object e in a)
				if (!Equals(e, def))
					return false;
			return true;
		}
		return false;
	}

	static readonly List<string> KeptStatics = new List<string>();

	/* Arrays kept: texture-derived sizes a dedicated boot never fills. Every
	 * other empty array (tileFrame, wallFrame, cavernMonsterType, buffAlpha,
	 * liquidAlpha, ...) takes the checkpoint value so both sides start equal;
	 * they are listed as "not kept". Null objects (ChromaPainter, ...) are
	 * always kept: the client dereferences them. */
	static readonly HashSet<string> KeepArrays = new HashSet<string> { "Main.backgroundWidth", "Main.backgroundHeight", "Main.displayWidth", "Main.displayHeight" };
	static readonly List<string> NotKept = new List<string>();

	static void KeepClientStatics(List<(FieldInfo f, string path, object v)> saved, List<string> repairs)
	{
		foreach (var (f, path, before) in saved) {
			object now = f.GetValue(null);
			if (!IsEmpty(now) || IsEmpty(before))
				continue;
			if (now != null && !KeepArrays.Contains(path)) {
				NotKept.Add(path);
				continue;
			}
			if (now is Array dst && before is Array src && dst.Length == src.Length && f.IsInitOnly)
				Array.Copy(src, dst, src.Length);
			else if (!f.IsInitOnly)
				f.SetValue(null, before);
			else
				continue;
			KeptStatics.Add(path + " (" + f.FieldType.Name + ")");
		}
		repairs.Add("client_static not kept (checkpoint value used): " + string.Join(", ", NotKept));
		repairs.Add("client_static kept " + KeptStatics.Count + " static fields the dedicated checkpoint left empty: " + string.Join(", ", KeptStatics));
	}

	/* 0083 RNG split. Main.rand is the world stream (_rand) only inside
	 * DoUpdateInWorld and the weather steps of Main.DoUpdate (updateCloudLayer,
	 * UpdateWeather); tile, wall and item icon animation run on _anim (seeded
	 * like the oracle's LuminiteClientFrame.Anim); everything else (music,
	 * clouds, rain, ambience, UI, draw) runs on _cos. Main.cs call sites:
	 * apply_client.py. No-ops until the tape runs.
	 * Draw-born state follows the same rule: dust born on _cos updates on _cos
	 * (MarkDust, DustSlot), draw-born gore takes the high slots (GoreSlot), and
	 * the particle systems (draw-time spawns such as TileDrawing's poo flies)
	 * update on _cos inside DoUpdateInWorld. Their numbers ride on the frame
	 * count, so on the world stream they are not reproducible run to run
	 * (pf-poo's first world-RNG difference moved t31, t33, t37, t49 across four
	 * client runs); the oracle (dedServ) has none of them. */
	static ClientRand _cos, _anim;
	static TimeSpan _clockOrigin = TimeSpan.Zero;
	static bool _clockArm;
	internal static float HourlyClock(GameTime gameTime)
	{
		if (_clockArm) {
			_clockOrigin = gameTime.TotalGameTime - TimeSpan.FromTicks(166667);
			_clockArm = false;
		}
		return (float)((gameTime.TotalGameTime - _clockOrigin).TotalSeconds % 3600.0);
	}
	internal static void RandWorld() { if (_phase == Phase.Running) Main.rand = _rand; }
	internal static void RandCosmetic() { if (_phase == Phase.Running) Main.rand = _cos; }
	internal static void RandAnim() { if (_phase == Phase.Running) Main.rand = _anim; }
	/* Main.UpdateAudio runs on its own stream (_aud): its rolls depend on the
	 * audio device (UpdateAudio_DecideOnNewMusic, Main.cs 11532, rolls only
	 * when audioSystem.IsTrackPlaying says no track plays), so on _cos they
	 * moved every later cosmetic draw (waterfall sparkles, draw-born dust)
	 * from run to run. The oracle has no audio. */
	static ClientRand _aud;
	const int AudSeed = 0x4155440;
	const int CloudSeed = 0x434C4F;
	const int TileDrawSeed = 0x544452;
	const int HitTileSeed = 0x485454;
	internal static void RandAudio() { if (_phase == Phase.Running) Main.rand = _aud; }

	/* Gores born on the cosmetic stream (the draw: liquid drips, tree
	 * leaves, TileDrawing emitters) live on it: their Gore.Update draws
	 * (Gore.cs, e.g. 346 for drips) would otherwise land in the world
	 * stream, which the oracle (no tile draw) never sees. Marked in
	 * Gore.NewGore, run in Main.DoUpdate's gore loop. */
	static readonly bool[] _drawGore = new bool[601];
	/* Gore.NewGore slot: a draw-born gore (cosmetic stream) takes the highest
	 * free slot, anything else the lowest (vanilla). How many gores a client
	 * draw makes varies run to run (its cosmetic draws do), and in vanilla's
	 * lowest-free order they push later world gores to other slots, changing
	 * the Gore.Update order and so which gore takes which world draw. */
	internal static int GoreSlot()
	{
		if (_phase == Phase.Running && ReferenceEquals(Main.rand, _cos)) {
			for (int i = 599; i >= 0; i--)
				if (!Main.gore[i].active)
					return i;
			return 600;
		}
		for (int i = 0; i < 600; i++)
			if (!Main.gore[i].active)
				return i;
		return 600;
	}
	internal static void MarkGore(int i) { if (i >= 0 && i < 600) _drawGore[i] = _phase == Phase.Running && Main.rand == _cos; }
	internal static void GoreUpdate(int i)
	{
		if (_phase != Phase.Running || !_drawGore[i]) {
			Main.gore[i].Update();
			return;
		}
		UnifiedRandom r = Main.rand;
		Main.rand = _cos;
		SuppressLight = true;
		try { Main.gore[i].Update(); }
		finally { Main.rand = r; SuppressLight = false; }
		if (!Main.gore[i].active)
			_drawGore[i] = false;
	}

	/* Dust born on the cosmetic stream (TileDrawing's torch flames, campfire
	 * smoke, draw-time sparkles) likewise: Dust.UpdateDust runs it on the
	 * cosmetic stream. Their Lighting.AddLight calls (Dust.cs 958, 1259, ...)
	 * are suppressed (SuppressLight), so the logged light map is the one the
	 * oracle can produce; the real client adds these flame lights. */
	internal static bool SuppressLight;
	static readonly bool[] _drawDust = new bool[6001];
	static UnifiedRandom _dustWorld;
	/* WaterfallManager.TrySparkling's dust 43 (WaterfallManager.cs 799-802) is
	 * born while drawing but is an ordinary dust in the real game: it lights
	 * itself and updates with the world. The oracle (strip 0109) models it the
	 * same way, so it is not marked draw-born (no cosmetic update, no
	 * SuppressLight). */
	internal static bool InWaterfallSparkle;
	internal static void MarkDust(int i) { if (i >= 0 && i < 6000) _drawDust[i] = _phase == Phase.Running && Main.rand == _cos && !InWaterfallSparkle; }
	/* Dust.NewDust's slot for a draw-born dust (cosmetic stream, not a
	 * waterfall sparkle): the highest free slot (6000 when none is free); -1
	 * for any other dust, which keeps vanilla's lowest-free search. */
	internal static int DrawDustSlot()
	{
		if (_phase != Phase.Running || !ReferenceEquals(Main.rand, _cos) || InWaterfallSparkle)
			return -1;
		for (int i = 5999; i >= 0; i--)
			if (!Main.dust[i].active)
				return i;
		return 6000;
	}
	internal static void DustLoopEnter() { _dustWorld = Main.rand; }
	internal static void DustSlot(int i)
	{
		if (_phase != Phase.Running || _dustWorld == null)
			return;
		bool cos = _drawDust[i] && Main.dust[i].active;
		Main.rand = cos ? _cos : _dustWorld;
		SuppressLight = cos;
		if (!Main.dust[i].active)
			_drawDust[i] = false;
	}
	internal static void DustLoopExit()
	{
		if (_dustWorld != null)
			Main.rand = _dustWorld;
		_dustWorld = null;
		SuppressLight = false;
	}

	/* Critter cages animate only once a draw has seen one (Main.critterCage,
	 * set in TileDrawing) and roll Main.rand when they do (Main.cs
	 * AnimateTiles_CritterCages). The oracle never draws, so it never
	 * animates them; whether a client does depends on what is on screen. The
	 * client gives them their own stream so _anim stays aligned with the
	 * oracle's LuminiteClientFrame.Anim. Cage frame counters are
	 * presentation. */
	internal const int CageSeed = 0x4C554D47; // "LUMG"
	static ClientRand _cage;
	internal static void RandCage(bool begin) { if (_phase == Phase.Running) Main.rand = begin ? _cage : _anim; }

	/* Every vanilla item, NPC and projectile texture loaded now, so
	 * TextureAssets.X[i].IsLoaded is true from the first tick as on the
	 * oracle (sizes from XNB headers there). A client otherwise loads them on
	 * first draw, and IsLoaded gates NPC frames (NPC.cs:11398, 50539) and
	 * item hitboxes (Item.cs:50401). */
	static string PreloadTextures()
	{
		var sw = Stopwatch.StartNew();
		int n = 0;
		foreach (var table in new[] { TextureAssets.Item, TextureAssets.Npc, TextureAssets.Projectile }) {
			for (int i = 0; i < table.Length; i++) {
				if (table[i] == null || table[i].IsLoaded || string.IsNullOrEmpty(table[i].Name))
					continue;
				table[i] = Main.Assets.Request<Texture2D>(table[i].Name, ReLogic.Content.AssetRequestMode.ImmediateLoad);
				n++;
			}
		}
		return "preloaded " + n + " item/NPC/projectile textures (ImmediateLoad, " + sw.ElapsedMilliseconds + " ms)";
	}

	/* Client state outside the tick schema that depends on what this process
	 * drew before the restore (the bootstrap world's warmup, or in a warm
	 * client the previous tape), set to a fresh client's: the oracle's 0109
	 * client frame starts from a new WaterfallManager (LuminiteClientFrame),
	 * the tile-placement preview and its caches keep the size of the
	 * largest object they have shown (TileObjectPreviewData.AllocateData,
	 * CopyFrom), a sky the previous tape activated (Moon Lord, pillars)
	 * would still tint Main.tileColor (SkyManager.ProcessTileColor), and the
	 * lighting engine's maps still hold the previous frames' light (a warm
	 * v3-walk-256 after fk-moonlord differed at B tick 3 by 0.4 in 7 cells). */
	static readonly string[] WaterfallCounters = { "currentMax", "findWaterfallCount", "wFallFrCounter", "regularFrame", "wFallFrCounter2", "slowFrame",
		"rainFrameCounter", "rainFrameForeground", "rainFrameBackground", "snowFrameCounter", "snowFrameForeground" };
	static string FreshClientState()
	{
		WaterfallManager wm = Main.instance.waterfallManager;
		foreach (string n in WaterfallCounters) {
			FieldInfo f = typeof(WaterfallManager).GetField(n, BindingFlags.Instance | BindingFlags.NonPublic);
			if (f == null)
				Fail("WaterfallManager." + n + " is missing");
			f.SetValue(wm, 0);
		}
		TileObject.objectPreview = new TileObjectPreviewData();
		TileObjectPreviewData.placementCache = null;
		TileObjectPreviewData.randomCache = null;
		Terraria.Graphics.Effects.SkyManager.Instance.Reset();
		Lighting.Clear();
		return "fresh client state before the restore: WaterfallManager " + string.Join(", ", WaterfallCounters) + " = 0 (no waterfalls found yet); TileObject.objectPreview new, TileObjectPreviewData placementCache and randomCache null; SkyManager.Reset (every sky reset, none active); Lighting.Clear (light maps empty, as in a process that has not lit a frame)";
	}

	static int _itemRotFrom = 51, _itemRotTo = 53;
	static Dictionary<string, string> _kvRaw = new Dictionary<string, string>();
	static string R(float v) => v.ToString("R", CultureInfo.InvariantCulture);

	static string Describe(Vector2 screenBefore)
	{
		return "screen " + Main.screenWidth + "x" + Main.screenHeight
			+ " backbuffer " + Main.instance.GraphicsDevice.PresentationParameters.BackBufferWidth + "x" + Main.instance.GraphicsDevice.PresentationParameters.BackBufferHeight
			+ " zoom " + Main.GameZoomTarget.ToString("R", CultureInfo.InvariantCulture) + "/" + Main.GameViewMatrix.Zoom.X.ToString("R", CultureInfo.InvariantCulture)
			+ " qaStyle " + Main.qaStyle + " gfxQuality " + Main.gfxQuality.ToString("R", CultureInfo.InvariantCulture)
			+ " FrameSkipMode " + Main.FrameSkipMode + " fixed_step " + Microsoft.Xna.Framework.LuminiteClientPins.FixedStep + " focus_pin " + Microsoft.Xna.Framework.LuminiteClientPins.Focus + " IsFixedTimeStep " + Main.instance.IsFixedTimeStep
			+ " light " + Lighting.Mode + " WaveQuality " + Main.WaveQuality + " storm " + Main.UseStormEffects + " heat " + Main.UseHeatDistortion
			+ " showItemText " + Main.showItemText + " ignoreErrors " + Main.ignoreErrors + " pin_clock " + _pinClock + " reseed " + _reseed
			+ " hasFocus " + Main.hasFocus + " isActive " + Main.instance.IsActive + " dedServ " + Main.dedServ + " netMode " + Main.netMode
			+ " updates_before " + _updates + " in_world_before " + _updatesInWorld
			+ " screenPosition_before " + screenBefore.X.ToString("R", CultureInfo.InvariantCulture) + "," + screenBefore.Y.ToString("R", CultureInfo.InvariantCulture)
			+ " screenPosition_restored " + Main.screenPosition.X.ToString("R", CultureInfo.InvariantCulture) + "," + Main.screenPosition.Y.ToString("R", CultureInfo.InvariantCulture)
			+ " gl " + (Main.instance.GraphicsDevice.Adapter?.Description ?? "?");
	}

	/* LuminiteTickTape.PinTickIdentity without the dedicated-boot repairs a
	 * client does not need (achievements, gore sizes, bestiary placeholder,
	 * viewport, fonts, CombatText font bypass). */
	static void PinClientIdentity(List<string> repairs)
	{
		/* The checkpoint comes from a dedicated boot: report and undo what it
		 * says about the process (netMode, dedServ, a pending netmode change
		 * that Main.DoUpdate would apply next frame). */
		FieldInfo target = typeof(Main).GetField("_targetNetMode", BindingFlags.Static | BindingFlags.NonPublic);
		FieldInfo pending = typeof(Main).GetField("_hasPendingNetmodeChange", BindingFlags.Static | BindingFlags.NonPublic);
		repairs.Add("restored process identity: netMode " + Main.netMode + " dedServ " + Main.dedServ + " _targetNetMode " + target?.GetValue(null)
			+ " _hasPendingNetmodeChange " + pending?.GetValue(null) + " gameMenu " + Main.gameMenu + " myPlayer " + Main.myPlayer + "; set to client single player");
		target?.SetValue(null, 0);
		pending?.SetValue(null, false);
		Main.dedServ = false;
		Main.netMode = 0;
		Main.gameMenu = false;
		Main.myPlayer = 0;
		if (!_showItemText) {
			Main.showItemText = false;
			repairs.Add("deviation Main.showItemText = false (as the oracle)");
		}
		Main.ignoreErrors = _ignoreErrors;
		repairs.Add("set Main.ignoreErrors = " + _ignoreErrors);
		LuminiteTickTape.Repairs.Clear();
		var template = new Player();
		var biomes = LoaderManager.Get<BiomeLoader>();
		FieldInfo interactList = typeof(Player).GetField("_projectilesToInteractWith", BindingFlags.Instance | BindingFlags.NonPublic);
		LuminiteTickStep.RepairMinionRuntimeState();
		for (int i = 0; i < Main.player.Length; i++) {
			Player slot = Main.player[i];
			if (slot == null)
				continue;
			if (slot.modBiomeFlags == null)
				biomes.SetupPlayer(slot);
			interactList?.SetValue(slot, new List<int>());
			if (slot.DpadRadial == null)
				slot.DpadRadial = new Player.SelectionRadial();
			if (slot.CircularRadial == null)
				slot.CircularRadial = new Player.SelectionRadial(Player.SelectionRadial.SelectionMode.RadialCircular);
			slot.releaseUseItem = true;
			if (slot.active)
				LuminiteTickTape.RepairNullFields(slot, template, "player[" + i.ToString(CultureInfo.InvariantCulture) + "]");
			if (slot.active)
				LuminiteClientFrame.RepairValueDefaults(slot, template, "player[" + i.ToString(CultureInfo.InvariantCulture) + "]", LuminiteTickTape.Repairs);
			/* 0124 (LuminiteTickTape.PinTickIdentity): Mount._mountSpecificData
			 * is schema-skipped; a restored drill (8) or type-35 mount gets the
			 * data SetMount creates (Mount.cs 4778-4782). Without it Mount.Draw
			 * threw on the first draw (h2-drill-key, Mount.cs 4433). */
			if (slot.active && slot.mount != null && slot.mount.Active && slot.mount._mountSpecificData == null) {
				string dataType = slot.mount.Type == 8 ? "DrillMountData" : slot.mount.Type == 35 ? "ExtraFrameMountData" : null;
				if (dataType != null) {
					Type t = typeof(Mount).GetNestedType(dataType, BindingFlags.NonPublic);
					if (t == null)
						Fail("Mount." + dataType + " is missing");
					slot.mount._mountSpecificData = Activator.CreateInstance(t, true);
					repairs.Add("0124 player[" + i.ToString(CultureInfo.InvariantCulture) + "] mount " + slot.mount.Type + ": new " + dataType);
				}
			}
		}
		repairs.AddRange(LuminiteTickTape.Repairs);
		int fixedItems = 0;
		foreach (Player pl in Main.player) {
			if (pl == null)
				continue;
			foreach (Item[] arr in new[] { pl.inventory, pl.armor, pl.dye, pl.miscEquips, pl.miscDyes, pl.bank?.item, pl.bank2?.item, pl.bank3?.item, pl.bank4?.item })
				if (arr != null)
					foreach (Item it in arr)
						fixedItems += RepairItem(it);
			fixedItems += RepairItem(pl.trashItem) + RepairItem(pl.lastVisualizedSelectedItem);
		}
		if (Main.item != null)
			foreach (Item it in Main.item)
				fixedItems += RepairItem(it);
		if (Main.chest != null)
			foreach (Chest c in Main.chest)
				if (c?.item != null)
					foreach (Item it in c.item)
						fixedItems += RepairItem(it);
		repairs.Add("filled Item.DamageType on " + fixedItems + " restored items (tML field outside the schema; from SetDefaults of the type, Default for air)");
		if (Main.projectile != null) {
			for (int i = 0; i < Main.projectile.Length; i++) {
				Projectile proj = Main.projectile[i];
				if (proj != null && proj.DamageType == null)
					proj.DamageType = DamageClass.Default;
			}
		}
		if (LuminiteTickHarness.FilmQuickKeys)
			repairs.Add("tape uses quick keys: ApplyFilmQuickKeys (Player.cs:20539) as in the oracle");
		if (LuminiteTickHarness.GameModeRepair != null)
			repairs.Add(LuminiteTickHarness.GameModeRepair);
	}

	static int RepairItem(Item item)
	{
		if (item == null || item.DamageType != null)
			return 0;
		if (item.type <= 0)
			item.DamageType = DamageClass.Default;
		else {
			var tmp = new Item();
			tmp.SetDefaults(item.type);
			item.DamageType = tmp.DamageType ?? DamageClass.Default;
		}
		return 1;
	}

	static string Abs(string key)
	{
		if (!_extra.TryGetValue(key, out string v) || v.Length == 0)
			return null;
		return v;
	}

	// ---- PreUpdatePlayers: apply the tape line -------------------------
	internal static void PreUpdatePlayers()
	{
		_tag = "upd";
		if (_phase != Phase.Running)
			return;
		ProjPos("players");
		if (_inTick) {
			_log.Event("exception", "tick " + (_done + 1) + " did not reach PostUpdateEverything (exception swallowed by Main.Update)");
			Finish("tick " + (_done + 1) + " did not finish");
			return;
		}
		_inTick = true;
		int i = _done;
		var a = _actions[i];
		if (i == 0 || !a.SameInput(_actions[i - 1]))
			_log.Event("input", a.Describe());
		Player player = Main.player[Main.myPlayer];
		/* As the oracle's tape loop: 0093 directives ("@T npc[N].life = V") and
		 * the aim-at-NPC state, then the action. With FullUpdate set, ApplyAction
		 * itself converts the tape's world target (or the 0093 aim point) to
		 * the mouse: mouse = target - screenPosition. */
		if (i == 0)
			LuminiteTickTape.AimWorldX = int.MinValue;
		LuminiteTickTape.ApplyDirectives(i, _log);
		LuminiteTickTape.ApplyAction(player, a);
		Vector2 sp = Main.screenPosition;
		if (sp != _lastScreen) {
			_log.Event("camera", "screenPosition " + sp.X.ToString("R", CultureInfo.InvariantCulture) + "," + sp.Y.ToString("R", CultureInfo.InvariantCulture)
				+ " mouse " + Main.mouseX + "," + Main.mouseY + " MouseWorld " + Main.MouseWorld.X.ToString("R", CultureInfo.InvariantCulture) + "," + Main.MouseWorld.Y.ToString("R", CultureInfo.InvariantCulture));
			_lastScreen = sp;
		}
		if (Main.netMode != 0 || Main.dedServ)
			_log.Event("client", "tick " + (i + 1) + " netMode " + Main.netMode + " dedServ " + Main.dedServ);
		if ((i & 63) == 0)
			Console.WriteLine("[luminite-client] tick " + (i + 1) + " / " + _ticks);
		if (_reseed) {
			var fresh = new UnifiedRandom(_reseedBase + i + 1);
			CopyRand(fresh, _rand);
			_log.Event("reseed", "tick " + (i + 1) + " seed " + (_reseedBase + i + 1));
		}
		_drawsBefore = _rand.Draws;
	}

	// ---- PostUpdateEverything: capture --------------------------------
	static readonly MethodInfo ArenaStart = typeof(LuminiteTickTape).GetMethod("ArenaStart", BindingFlags.Static | BindingFlags.NonPublic)
		?? throw new MissingMethodException("LuminiteTickTape.ArenaStart");
	static readonly MethodInfo ArenaFenceClamp = typeof(LuminiteTickTape).GetMethod("ArenaFenceClamp", BindingFlags.Static | BindingFlags.NonPublic)
		?? throw new MissingMethodException("LuminiteTickTape.ArenaFenceClamp");

	internal static void PostUpdateEverything()
	{
		_tag = "post";
		if (_phase != Phase.Running || !_inTick)
			return;
		/* 0099: tick_env te_tick after the verified tick (LuminiteTickTape.cs
		 * 561-563): fence, critters. No-ops unless the tape sets arena keys. */
		ArenaFenceClamp.Invoke(null, null);
		LuminiteTickTape.ArenaDespawn();
		_inTick = false;
		Main.player[Main.myPlayer].isControlledByFilm = false;
		_done++;
		Capture();
		if (Shots.Contains(_done)) {
			_shotPending = true;
			_shotTick = _done;
		}
		if (_done >= _ticks) {
			Finish("");
			return;
		}
		_log.BeginTick(_done + 1);
		LuminiteGenRandTrace.BeginTick(_done + 1, _config);
		_tag = "draw";
	}

	/* debug = projpos: projectile positions as captured, checked again after
	 * each draw and at the next tick's player update (event "projpos"). */
	static Vector2[] _projPos;
	static void ProjPos(string when)
	{
		if (!_extraDebug.Contains("projpos") || _done > 12)
			return;
		_projPos ??= new Vector2[Main.maxProjectiles];
		if (when == "capture") {
			for (int i = 0; i < Main.maxProjectiles; i++)
				_projPos[i] = Main.projectile[i].position;
			return;
		}
		for (int i = 0; i < Main.maxProjectiles; i++)
			if (Main.projectile[i].active && Main.projectile[i].position != _projPos[i]) {
				_log?.Event("projpos", when + " after tick " + _done + " proj " + i + " type " + Main.projectile[i].type + " position " + R(_projPos[i].X) + "," + R(_projPos[i].Y)
					+ " -> " + R(Main.projectile[i].position.X) + "," + R(Main.projectile[i].position.Y) + " <- " + new StackTrace(1, true).ToString().Replace("\n", " | "));
				_projPos[i] = Main.projectile[i].position;
			}
	}

	/* debug = dustkill: dust active at the capture and inactive after the
	 * draw that follows (event "dustkill", with the dust's tile light). */
	static bool[] _dustActive;
	static void DustKill(string when)
	{
		if (!_extraDebug.Contains("dustkill"))
			return;
		_dustActive ??= new bool[6000];
		for (int i = 0; i < 6000; i++) {
			Dust d = Main.dust[i];
			if (when == "draw" && _dustActive[i] && !d.active)
				_log?.Event("dustkill", "draw after tick " + _done + " dust " + i + " type " + d.type + " position " + R(d.position.X) + "," + R(d.position.Y)
					+ " light " + Lighting.GetColor((int)((d.position.X + 4f) / 16f), (int)((d.position.Y + 4f) / 16f)).ToString());
			_dustActive[i] = d.active;
		}
	}

	static void Capture()
	{
		ProjPos("capture");
		DustKill("capture");
		UnifiedRandom held = Main.rand;
		var plain = new UnifiedRandom(0);
		CopyRand(_rand, plain);
		Main.rand = plain;
		ulong state = _rand.LuminiteStateDigest((ulong)_rand.Draws);
		_log.Capture(_rand.Draws, state);
		Main.rand = _rand;
		if (!ReferenceEquals(held, _rand))
			CopyRand(_rand, held);
	}

	static void OnPostDraw(GameTime gt)
	{
		_draws++;
		if (_phase == Phase.Running) {
			ProjPos("draw");
			DustKill("draw");
		}
		if (_phase == Phase.Running)
			_tag = "draw";
		if (!_shotPending)
			return;
		_shotPending = false;
		try {
			var gd = Main.instance.GraphicsDevice;
			int w = gd.PresentationParameters.BackBufferWidth, h = gd.PresentationParameters.BackBufferHeight;
			var data = new Color[w * h];
			gd.GetBackBufferData(data);
			Microsoft.Xna.Framework.RenderBenchHooks.WritePam(Path.Combine(_outDir, "shot-" + _shotTick.ToString("D5", CultureInfo.InvariantCulture) + ".pam"), data, w, h);
		}
		catch (Exception e) {
			Console.WriteLine("[luminite-client] screenshot failed: " + e.Message);
		}
	}

	static void OnFirstChance(object sender, System.Runtime.ExceptionServices.FirstChanceExceptionEventArgs e)
	{
		if (_phase != Phase.Running || _log == null || _firstChance >= 50)
			return;
		_firstChance++;
		string[] lines = new StackTrace(1, true).ToString().Split('\n');
		var top = new StringBuilder();
		for (int i = 0; i < lines.Length && i < 6; i++)
			top.Append(lines[i].Trim()).Append(" | ");
		_log.Event("first_chance", "tag=" + _tag + " thread=" + Environment.CurrentManagedThreadId + " " + e.Exception.GetType().Name + ": " + e.Exception.Message + " at " + top);
	}

	static void Finish(string error)
	{
		if (_phase == Phase.Done)
			return;
		_phase = Phase.Done;
		AppDomain.CurrentDomain.FirstChanceException -= OnFirstChance;
		double ms = _sw?.Elapsed.TotalMilliseconds ?? 0;
		using var stream = new MemoryStream();
		using (var writer = new Utf8JsonWriter(stream, new JsonWriterOptions { Indented = true })) {
			writer.WriteStartObject();
			writer.WriteNumber("format_version", LuminiteStateLog.Version);
			writer.WriteString("player_update", "full");
			writer.WriteString("runner", "client");
			writer.WriteNumber("ticks", _ticks);
			writer.WriteNumber("ticks_run", _done);
			writer.WriteString("error", error);
			writer.WriteNumber("wall_ms", ms);
			writer.WriteNumber("updates_total", _updates);
			writer.WriteNumber("draws_total", _draws);
			writer.WriteNumber("first_chance_exceptions", _firstChance);
			writer.WriteBoolean("reseed", _reseed);
			writer.WriteNumber("encode_ms", _log.EncodeMs);
			writer.WriteNumber("entry_records", _log.Entries);
			writer.WriteNumber("chunk_records", _log.Chunks);
			writer.WriteNumber("bytes_raw", _log.BytesRaw);
			writer.WriteString("schema_sha256", LuminiteTickOracle.SchemaSha256 ?? "");
			writer.WriteEndObject();
		}
		_log.WriteSummary(Encoding.UTF8.GetString(stream.ToArray()));
		_log.Dispose();
		LuminiteStateLog.Active = null;
		Console.WriteLine("[luminite-client] done ticks=" + _done + " error='" + error + "' wall_ms=" + ms.ToString("F0", CultureInfo.InvariantCulture));
		File.WriteAllText(Path.Combine(_outDir, "DONE"), error.Length == 0 ? "ok\n" : error + "\n");
		if (error.Length == 0 && Batch.Count > 0) {
			ResetForNext(Batch.Dequeue());
			return;
		}
		if (_exitWhenDone)
			Environment.Exit(error.Length == 0 ? 0 : 3);
	}

	/* Warm client: back to the state a fresh launch has at its first in-world
	 * frame, for the driver's own statics (the game's state is the next
	 * checkpoint's restore). The A,B,A self-test (scripts/client-sweep.sh
	 * WARM=1) checks that nothing else carries over. */
	static void ResetForNext(string conf)
	{
		CloseTraces();
		ConfPath = conf;
		_phase = Phase.Warmup;
		_warmFrames = 0;
		Shots.Clear();
		StackSites = Array.Empty<string>();
		_extraDebug = "";
		_stacks = 0;
		_shotPending = false;
		_shotTick = 0;
		_actions = null;
		_ticks = 0;
		_done = 0;
		_inTick = false;
		_log = null;
		_rand = null;
		_sw = null;
		_updates = _updatesInWorld = _framesNoTick = _draws = 0;
		_drawsBefore = 0;
		_firstChance = 0;
		_lastScreen = new Vector2(float.NaN, float.NaN);
		_clockOrigin = TimeSpan.Zero;
		_clockArm = false;
		Array.Clear(_drawGore);
		Array.Clear(_drawDust);
		_dustWorld = null;
		InWaterfallSparkle = false;
		SuppressLight = false;
		OracleTick = 0;
		KeptStatics.Clear();
		NotKept.Clear();
		_warmupFrames = 60; _showItemText = true; _ignoreErrors = false; _pinClock = true; _reseed = false; _reseedBase = 0x4c554d; _exitWhenDone = true;
		ReadClientConf();
		Console.WriteLine("[luminite-client] warm: next conf " + ConfPath + " out " + _outDir);
	}

	/* The light map (0089) and genRand (0082) traces open on their first
	 * BeginTick and close at process exit; a warm client closes them after
	 * each tape and re-arms them for the next one's tape conf. */
	static void CloseTraces()
	{
		const BindingFlags SN = BindingFlags.Static | BindingFlags.NonPublic | BindingFlags.Public;
		foreach (Type t in new[] { typeof(LuminiteLightLog), typeof(LuminiteGenRandTrace) }) {
			MethodInfo close = t.GetMethod("Close", SN);
			FieldInfo chk = t.GetField("_checked", SN);
			if (close == null || chk == null)
				Fail(t.Name + ".Close or _checked is missing");
			close.Invoke(null, null);
			chk.SetValue(null, false);
			t.GetField("_tick", SN)?.SetValue(null, 0);
		}
		LuminiteLightLog.Level = 0;
	}

	static void Fail(string msg)
	{
		Console.Error.WriteLine("[luminite-client] FAIL " + msg);
		try { File.WriteAllText(Path.Combine(_outDir ?? ".", "DONE"), "FAIL " + msg + "\n"); } catch { }
		Environment.Exit(2);
	}

	static readonly FieldInfo RandINext = typeof(UnifiedRandom).GetField("inext", BindingFlags.Instance | BindingFlags.NonPublic);
	static readonly FieldInfo RandINextP = typeof(UnifiedRandom).GetField("inextp", BindingFlags.Instance | BindingFlags.NonPublic);
	static readonly FieldInfo RandSeedArray = typeof(UnifiedRandom).GetField("SeedArray", BindingFlags.Instance | BindingFlags.NonPublic);

	static void CopyRand(UnifiedRandom src, UnifiedRandom dst)
	{
		RandINext.SetValue(dst, RandINext.GetValue(src));
		RandINextP.SetValue(dst, RandINextP.GetValue(src));
		Array.Copy((int[])RandSeedArray.GetValue(src), (int[])RandSeedArray.GetValue(dst), 56);
	}

	/* LuminiteTickTape.CountingRand plus a phase tag on every site that is
	 * not inside DoUpdateInWorld's player-to-world update ("upd"):
	 *   pre   Main.DoUpdate before PreUpdateEntities (rain, clouds, weather,
	 *         ambience, snow, sandstorm dust, UI, audio)
	 *   ent   PreUpdateEntities to PreUpdatePlayers (stars, clouds,
	 *         particle systems)
	 *   post  after PostUpdateEverything, before the draw
	 *   draw  Main.Draw
	 * and the thread when it is not the main thread. */
	internal sealed class ClientRand : UnifiedRandom
	{
		internal long Draws;
		readonly string _streamTag;
		internal ClientRand(string streamTag) { _streamTag = streamTag; }
		static readonly object SiteLock = new object();
		static readonly Dictionary<(IntPtr, int), string> SiteCache = new Dictionary<(IntPtr, int), string>();
		static readonly Dictionary<IntPtr, bool> HelperFrame = new Dictionary<IntPtr, bool>();

		public override int Next() { Draws += 1; int r = base.Next(); Trace("Next", 0, 0, r); return r; }
		public override int Next(int maxValue) { Draws += 1; int r = base.Next(maxValue); Trace("Next1", maxValue, 0, r); return r; }
		public override int Next(int minValue, int maxValue)
		{
			long span = (long)maxValue - (long)minValue;
			Draws += span <= int.MaxValue ? 1 : 2;
			int r = base.Next(minValue, maxValue);
			Trace("Next2", minValue, maxValue, r);
			return r;
		}
		public override double NextDouble()
		{
			Draws += 1;
			double r = base.NextDouble();
			LuminiteStateLog log = LuminiteStateLog.Active;
			if (log != null && log.RngTraceOn)
				log.RngDraw("NextDouble", 0, 0, BitConverter.DoubleToInt64Bits(r).ToString("x16", CultureInfo.InvariantCulture), Site(_streamTag));
			return r;
		}
		public override void NextBytes(byte[] buffer)
		{
			Draws += buffer.Length;
			base.NextBytes(buffer);
			Trace("NextBytes", buffer.Length, 0, 0);
		}

		void Trace(string op, long a, long b, int r)
		{
			LuminiteStateLog log = LuminiteStateLog.Active;
			if (log == null || !log.RngTraceOn)
				return;
			log.RngDraw(op, a, b, r.ToString(CultureInfo.InvariantCulture), Site(_streamTag));
		}

		[MethodImpl(MethodImplOptions.NoInlining)]
		static string Site(string streamTag)
		{
			string site;
			lock (SiteLock)
				site = SiteOf(new StackTrace(2, false));
			if (StackSites.Length > 0 && _stacks < 40)
				foreach (string want in StackSites)
					if (site.Contains(want)) {
						_stacks++;
						string[] fr = new StackTrace(2, true).ToString().Split('\n');
						var sb = new StringBuilder();
						for (int k = 0; k < fr.Length && k < 14; k++)
							sb.Append(fr[k].Trim()).Append(" | ");
						LuminiteStateLog.Active?.Event("stack", "[" + LuminiteClient.Tag + "] " + site + " <- " + sb);
						break;
					}
			/* world draws are untagged (compared with the oracle); cosmetic and
			 * animation streams carry their stream and phase. */
			string tag = streamTag == null ? null : streamTag + " " + LuminiteClient.Tag;
			int tid = Environment.CurrentManagedThreadId;
			if (tid != _mainThread)
				return "[" + (tag ?? "world") + " t" + tid + "] " + site;
			return tag == null ? site : "[" + tag + "] " + site;
		}

		static string SiteOf(StackTrace quick)
		{
			for (int i = 0; i < quick.FrameCount && i < 8; i++) {
				StackFrame frame = quick.GetFrame(i);
				MethodBase method = frame?.GetMethod();
				if (method == null)
					continue;
				IntPtr handle;
				try { handle = method.MethodHandle.Value; }
				catch (Exception) { break; }
				if (!HelperFrame.TryGetValue(handle, out bool helper)) {
					string name = method.DeclaringType?.Name ?? "";
					helper = name == "UnifiedRandom" || name == "Utils" || name == "ClientRand";
					HelperFrame[handle] = helper;
				}
				if (helper)
					continue;
				var key = (handle, frame.GetILOffset());
				if (SiteCache.TryGetValue(key, out string site))
					return site;
				site = Full();
				SiteCache[key] = site;
				return site;
			}
			return Full();
		}

		[MethodImpl(MethodImplOptions.NoInlining)]
		static string Full()
		{
			var trace = new StackTrace(1, true);
			for (int i = 0; i < trace.FrameCount && i < 12; i++) {
				StackFrame frame = trace.GetFrame(i);
				MethodBase method = frame?.GetMethod();
				if (method == null)
					continue;
				string type = method.DeclaringType?.Name ?? "";
				if (type == "UnifiedRandom" || type == "Utils" || type == "ClientRand")
					continue;
				int line = frame.GetFileLineNumber();
				string file = frame.GetFileName();
				string where = type + "." + method.Name;
				if (line > 0 && file != null)
					return Path.GetFileName(file) + ":" + line.ToString(CultureInfo.InvariantCulture) + " " + where;
				return where + "+" + frame.GetILOffset().ToString(CultureInfo.InvariantCulture);
			}
			return "?";
		}
	}
}

/* The mod side: a ModSystem in tModLoader.dll, autoloaded by the built-in
 * ModLoader mod (Mod.Internals.cs Autoload over the whole assembly). It
 * loads only when the client was launched with -luminiteclient. */
internal sealed class LuminiteClientSystem : ModSystem
{
	public override bool IsLoadingEnabled(Mod mod) => LuminiteClient.Enabled || LuminiteClient.OracleReseed != null || LuminiteClient.Probe || LuminiteClient.ClientLoop;
	public override void PreUpdateEntities() { if (LuminiteClient.Enabled) LuminiteClient.PreUpdateEntities(); }
	public override void PreUpdatePlayers()
	{
		if (LuminiteClient.Enabled)
			LuminiteClient.PreUpdatePlayers();
		else {
			LuminiteClient.OracleWeather(LuminiteClient.OracleTick);
			LuminiteClient.OracleReseedNow();
			LuminiteClient.OracleClientLoop(LuminiteClient.OracleTick);
		}
		LuminiteClient.ProbeNow("pre", LuminiteClient.Enabled ? LuminiteClient.Done + 1 : LuminiteClient.OracleTick);
	}
	public override void PostUpdatePlayers() => LuminiteClient.ProbeNow("post", LuminiteClient.Enabled ? LuminiteClient.Done + 1 : LuminiteClient.OracleTick);
	/* The tick is captured at the end of DoUpdateInWorld (apply_client.py), after
	 * the tail PostUpdateEverything precedes: chest frames, cameraLerp (Main.cs
	 * 15512-15527), where the oracle's capture also falls. */
}
