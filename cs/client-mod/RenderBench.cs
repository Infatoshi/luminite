// render-bench controller (out/render-bench only). RENDERBENCH=1.
// Pins a fixed noon surface view, runs warmup -> no-sync -> sync phases,
// dumps per-frame and per-segment timing, a backbuffer screenshot and the
// scene render targets, then exits.
using System;
using System.Diagnostics;
using System.Globalization;
using System.IO;
using Microsoft.Xna.Framework;
using Microsoft.Xna.Framework.Graphics;
using Terraria.Graphics.Light;

namespace Terraria;

internal static class RenderBench
{
	static readonly double WarmupS = Env("RENDERBENCH_WARMUP_S", 8);
	static readonly double Phase1S = Env("RENDERBENCH_P1_S", 15);
	static readonly double Phase2S = Env("RENDERBENCH_P2_S", 10);
	static readonly int MinFrames = (int)Env("RENDERBENCH_MIN_FRAMES", 120);
	static long _phaseStart;
	static int _phaseFrames;
	static bool _started;
	static bool _hooked;
	static int _shotFrames = -1;

	static double Env(string k, double d)
	{
		var v = Environment.GetEnvironmentVariable(k);
		return double.TryParse(v, NumberStyles.Float, CultureInfo.InvariantCulture, out var x) ? x : d;
	}

	static double Elapsed => (Stopwatch.GetTimestamp() - _phaseStart) / (double)Stopwatch.Frequency;

	public static void OnUpdate(Main game)
	{
		if (!RenderBenchHooks.Enabled)
			return;
		if (!_hooked) {
			_hooked = true;
			game.InactiveSleepTime = TimeSpan.Zero;
			for (int i = 0; i < RenderBenchHooks.NSEG; i++)
				RenderBenchHooks.SegNames[i] = TimeLogger.DetailedName(i);
			RenderBenchHooks.ExtraDump = DumpTargets;
			// The window is created at the bench size (FNA DefaultBackBuffer patch), so
			// Main.SetDisplayMode sees no change and never updates screenWidth from its
			// 1152x864 default. Set it explicitly.
			int w = RenderBenchHooks.EnvInt("TERRARL_WIN_WIDTH", Main.screenWidth), h = RenderBenchHooks.EnvInt("TERRARL_WIN_HEIGHT", Main.screenHeight);
			Main.screenWidth = w; Main.screenHeight = h;
			Main.PendingResolutionWidth = w; Main.PendingResolutionHeight = h;
			Terraria.GameInput.PlayerInput.CacheOriginalScreenDimensions();
			Console.WriteLine($"[renderbench] screen set to {w}x{h}, backbuffer {game.GraphicsDevice.PresentationParameters.BackBufferWidth}x{game.GraphicsDevice.PresentationParameters.BackBufferHeight}");
		}
		if (Main.gameMenu)
			return;
		Pin();
		if (!_started) {
			_started = true;
			_phaseStart = Stopwatch.GetTimestamp();
			_phaseFrames = 0;
			Console.WriteLine($"[renderbench] in world: screen={Main.screenWidth}x{Main.screenHeight} light={Lighting.Mode} drawToScreen={Main.drawToScreen} offScreenRange={Main.offScreenRange} zoom={Main.GameViewMatrix.Zoom.X} isActive={game.IsActive}");
		}
		_phaseFrames++;
		switch (RenderBenchHooks.Phase) {
			case 0:
				if (Elapsed >= WarmupS && _phaseFrames >= 60)
					Next(1);
				break;
			case 1:
				if (Elapsed >= Phase1S && _phaseFrames >= MinFrames)
					Next(2);
				break;
			case 2:
				if (_shotFrames < 0 && Elapsed >= Phase2S && _phaseFrames >= MinFrames / 2) {
					RenderBenchHooks.ScreenshotName = "final";
					RenderBenchHooks.WantScreenshot = true;
					_shotFrames = 0;
				}
				else if (_shotFrames >= 0 && ++_shotFrames >= 3) {
					Next(3);
					var p = Main.LocalPlayer;
					string meta = $"screen={Main.screenWidth}x{Main.screenHeight}\nlight_mode={Lighting.Mode}\ndrawToScreen={Main.drawToScreen}\noffScreenRange={Main.offScreenRange}\nqaStyle={Main.qaStyle}\ngfxQuality={Main.gfxQuality}\nplayer_tile={(int)(p.Center.X / 16)},{(int)(p.Center.Y / 16)}\nscreenPosition={Main.screenPosition.X},{Main.screenPosition.Y}\nactive_npcs={CountNpcs()}\nactive_dust={CountDust()}\nactive_gore={CountGore()}\nactive_proj={CountProj()}\nisActive={game.IsActive}\nworld={Main.maxTilesX}x{Main.maxTilesY} seed={Main.ActiveWorldFileData?.SeedText}\nprocessors={Environment.ProcessorCount}\n";
					RenderBenchHooks.Dump(meta);
					Console.Out.Flush();
					Environment.Exit(0);
				}
				break;
		}
	}

	static void Next(int ph)
	{
		Console.WriteLine($"[renderbench] phase {RenderBenchHooks.Phase} -> {ph} after {Elapsed:F1}s, {_phaseFrames} frames");
		if (ph == 1) {
			RenderBenchHooks.ScreenshotName = "warm";
			RenderBenchHooks.WantScreenshot = true;
		}
		RenderBenchHooks.Phase = ph;
		_phaseStart = Stopwatch.GetTimestamp();
		_phaseFrames = 0;
	}

	static void Pin()
	{
		Main.dayTime = true;
		Main.time = 27000.0;
		Main.raining = false;
		Main.rainTime = 0;
		Main.maxRaining = 0f;
		Main.qaStyle = 1;
		Main.mapEnabled = true;
		var p = Main.LocalPlayer;
		p.immune = true;
		p.immuneTime = 600;
		p.immuneNoBlink = true;
		p.statLife = p.statLifeMax2;
	}

	static int CountNpcs() { int c = 0; foreach (var n in Main.npc) if (n != null && n.active) c++; return c; }
	static int CountDust() { int c = 0; foreach (var d in Main.dust) if (d != null && d.active) c++; return c; }
	static int CountGore() { int c = 0; foreach (var g in Main.gore) if (g != null && g.active) c++; return c; }
	static int CountProj() { int c = 0; foreach (var q in Main.projectile) if (q != null && q.active) c++; return c; }

	static void DumpTargets(string dir)
	{
		var m = Main.instance;
		Dump(dir, "rt-tile", m.tileTarget);
		Dump(dir, "rt-tile2", m.tile2Target);
		Dump(dir, "rt-wall", m.wallTarget);
		Dump(dir, "rt-black", m.blackTarget);
		Dump(dir, "rt-background", m.backgroundTarget);
		Dump(dir, "rt-backwater", m.backWaterTarget);
		Dump(dir, "rt-water", Main.waterTarget);
		// light map (tile-resolution) for the fixed view
		try {
			int x0 = (int)(Main.screenPosition.X / 16) - 2, y0 = (int)(Main.screenPosition.Y / 16) - 2;
			int w = Main.screenWidth / 16 + 5, h = Main.screenHeight / 16 + 5;
			using var sw = new StreamWriter(Path.Combine(dir, "lightmap.csv"));
			sw.WriteLine($"# x0={x0} y0={y0} w={w} h={h} GlobalBrightness={Lighting.GlobalBrightness}");
			for (int y = y0; y < y0 + h; y++) {
				for (int x = x0; x < x0 + w; x++) {
					var c = Lighting.GetColor(x, y);
					sw.Write($"{c.R}/{c.G}/{c.B}");
					sw.Write(x + 1 < x0 + w ? "," : "\n");
				}
			}
		}
		catch (Exception e) { Console.WriteLine("[renderbench] lightmap dump failed: " + e.Message); }
	}

	static void Dump(string dir, string name, RenderTarget2D rt)
	{
		if (rt == null) return;
		try {
			var data = new Color[rt.Width * rt.Height];
			rt.GetData(data);
			RenderBenchHooks.WritePam(Path.Combine(dir, name + ".pam"), data, rt.Width, rt.Height);
		}
		catch (Exception e) { Console.WriteLine($"[renderbench] dump {name} failed: {e.Message}"); }
	}
}
