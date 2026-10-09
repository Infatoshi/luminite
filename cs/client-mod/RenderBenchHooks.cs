// render-bench instrumentation (out/render-bench only; never in the oracle tree).
// Enabled with RENDERBENCH=1. Counts GL draws, sprites and quads, times the
// FNA tick (update / draw / present) and Terraria's TimeLogger segments.
// Phase 0 = warmup (no recording), 1 = no-sync measurement, 2 = sync
// measurement (glFinish at every TimeLogger boundary), 3 = done.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Globalization;
using System.IO;
using System.Runtime.InteropServices;
using System.Text;

namespace Microsoft.Xna.Framework
{
	public static class RenderBenchHooks
	{
		public static readonly bool Enabled = Environment.GetEnvironmentVariable("RENDERBENCH") == "1";
		public static readonly string OutDir = Environment.GetEnvironmentVariable("RENDERBENCH_OUT") ?? "/tmp";
		public static int Phase;
		public static int EnvInt(string k, int d) => Enabled && int.TryParse(Environment.GetEnvironmentVariable(k), out int v) ? v : d;
		public static bool Sync => Phase == 2;
		public static bool Recording => Phase == 1 || Phase == 2;
		public static int FrameTag;      // Main.renderCount at draw start
		public static int LightState;    // lighting engine state run this frame
		public static bool WantScreenshot;
		public static string ScreenshotName = "frame";
		public static Action<string> ExtraDump; // Terraria-side RT dump

		// cumulative counters
		public static long DrawCalls, Prims, RTSwitches, Sprites, TileQuads, Clears;
		public static double SpriteArea, TileArea;

		public const int NSEG = 40;
		static readonly Stopwatch Clock = Stopwatch.StartNew();
		static double Now => Clock.Elapsed.TotalMilliseconds;

		// per-phase accumulators [phase 1..2][id]
		static readonly double[,] segMs = new double[3, NSEG];
		static readonly double[,] gapMs = new double[3, NSEG + 1];
		static readonly long[,] segN = new long[3, NSEG];
		static readonly long[,] gapN = new long[3, NSEG + 1];
		static readonly double[,] segSprites = new double[3, NSEG];
		static readonly double[,] segTileQ = new double[3, NSEG];
		static readonly double[,] segDraws = new double[3, NSEG];
		static readonly double[,] segArea = new double[3, NSEG];
		static readonly double[,] gapSprites = new double[3, NSEG + 1];
		static readonly double[,] gapTileQ = new double[3, NSEG + 1];
		static readonly double[,] gapDraws = new double[3, NSEG + 1];
		static readonly double[,] gapArea = new double[3, NSEG + 1];
		static readonly double[,] drawTimeMs = new double[3, 10];
		static readonly long[,] drawTimeN = new long[3, 10];
		static readonly double[,] lightMs = new double[3, 5];
		static readonly long[,] lightN = new long[3, 5];
		public static readonly string[] SegNames = new string[NSEG];

		static double lastMark;
		static int lastId = NSEG; // NSEG = frame start
		static long cSpr, cTq, cDraw; static double cArea;

		// per-frame
		struct FrameRec
		{
			public int phase, tag, lstate;
			public double tick, update, draw, finish, present;
			public long draws, prims, sprites, tq, rts, clears;
			public double sarea, tarea, light;
		}
		static readonly List<FrameRec> frames = new List<FrameRec>(200000);
		static double tickStart = -1, uStart, dStart, fStart, pStart;
		static FrameRec cur;
		static long f0Draw, f0Prim, f0Spr, f0Tq, f0Rt, f0Clr; static double f0SA, f0TA;
		public static double FrameLightMs;

		// --- GL ---
		[UnmanagedFunctionPointer(CallingConvention.Cdecl)] delegate void GlVoid();
		[UnmanagedFunctionPointer(CallingConvention.Cdecl)] delegate IntPtr GlGetString(uint name);
		static GlVoid glFinish;
		static GlGetString glGetString;
		public static string GlVendor = "", GlRenderer = "", GlVersion = "";

		static void InitGl()
		{
			if (glFinish != null) return;
			IntPtr p = SDL2.SDL.SDL_GL_GetProcAddress("glFinish");
			glFinish = Marshal.GetDelegateForFunctionPointer<GlVoid>(p);
			IntPtr q = SDL2.SDL.SDL_GL_GetProcAddress("glGetString");
			glGetString = Marshal.GetDelegateForFunctionPointer<GlGetString>(q);
			GlVendor = Marshal.PtrToStringAnsi(glGetString(0x1F00)) ?? "";
			GlRenderer = Marshal.PtrToStringAnsi(glGetString(0x1F01)) ?? "";
			GlVersion = Marshal.PtrToStringAnsi(glGetString(0x1F02)) ?? "";
			Console.WriteLine($"[renderbench] GL vendor={GlVendor} renderer={GlRenderer} version={GlVersion}");
		}

		public static void Finish()
		{
			InitGl();
			glFinish();
		}

		// --- counters (FNA side) ---
		public static void OnDraw(int prims) { DrawCalls++; Prims += prims; }
		public static void OnRT() { RTSwitches++; }
		public static void OnClear() { Clears++; }
		public static void OnSprite(float w, float h) { Sprites++; SpriteArea += Math.Abs(w * h); }
		public static void OnTileQuad(float w, float h) { TileQuads++; TileArea += Math.Abs(w * h); }

		// --- TimeLogger side ---
		static bool InDraw;
		static void Close(bool isMark, int id)
		{
			if (!Recording || !InDraw) return;
			if (Sync) Finish();
			double t = Now;
			double dt = t - lastMark;
			long ds = Sprites - cSpr, dq = TileQuads - cTq, dd = DrawCalls - cDraw;
			double da = SpriteArea + TileArea - cArea;
			if (isMark && id >= 0 && id < NSEG) {
				segMs[Phase, id] += dt; segN[Phase, id]++;
				segSprites[Phase, id] += ds; segTileQ[Phase, id] += dq; segDraws[Phase, id] += dd; segArea[Phase, id] += da;
				lastId = id;
			}
			else {
				gapMs[Phase, lastId] += dt; gapN[Phase, lastId]++;
				gapSprites[Phase, lastId] += ds; gapTileQ[Phase, lastId] += dq; gapDraws[Phase, lastId] += dd; gapArea[Phase, lastId] += da;
			}
			lastMark = t; cSpr = Sprites; cTq = TileQuads; cDraw = DrawCalls; cArea = SpriteArea + TileArea;
		}

		public static void FrameBegin()
		{
			if (!Recording) return;
			if (Sync) Finish();
			// time from Draw() entry to TimeLogger.NewDrawFrame -> gap bucket "frame start"
			lastId = NSEG;
			lastMark = dStart;
			cSpr = f0Spr; cTq = f0Tq; cDraw = f0Draw; cArea = f0SA + f0TA;
			Close(false, -1);
			lastId = NSEG;
		}
		public static void Mark(int id) => Close(true, id);
		public static void Reset() => Close(false, -1);
		public static void FrameEnd() => Close(false, -1);

		public static void DrawTime(int k, double ms)
		{
			if (!Recording || k < 0 || k >= 10) return;
			drawTimeMs[Phase, k] += ms; drawTimeN[Phase, k]++;
		}
		public static void LightTime(int k, double ms)
		{
			if (!Recording || k < 0 || k >= 5) return;
			if (k == 0) return;
			lightMs[Phase, k] += ms; lightN[Phase, k]++;
			LightState = k; FrameLightMs += ms;
		}

		// --- FNA tick side ---
		public static void TickBegin()
		{
			double t = Now;
			if (tickStart >= 0 && Recording) {
				cur.tick = t - tickStart;
				frames.Add(cur);
			}
			tickStart = t;
			cur = default;
			cur.phase = Phase;
		}
		public static void UpdateBegin() { uStart = Now; }
		public static void UpdateEnd() { cur.update += Now - uStart; }
		public static void DrawBegin()
		{
			dStart = Now;
			f0Draw = DrawCalls; f0Prim = Prims; f0Spr = Sprites; f0Tq = TileQuads; f0Rt = RTSwitches; f0Clr = Clears;
			f0SA = SpriteArea; f0TA = TileArea; FrameLightMs = 0; LightState = 0;
			InDraw = true;
		}
		public static void DrawEnd()
		{
			Close(false, -1); // tail after EndDrawFrame
			InDraw = false;
			double t = Now;
			cur.draw = t - dStart;
			if (Sync) { Finish(); }
			fStart = t;
			cur.finish = Now - fStart;
			cur.tag = FrameTag; cur.lstate = LightState; cur.light = FrameLightMs;
			cur.draws = DrawCalls - f0Draw; cur.prims = Prims - f0Prim; cur.sprites = Sprites - f0Spr;
			cur.tq = TileQuads - f0Tq; cur.rts = RTSwitches - f0Rt; cur.clears = Clears - f0Clr;
			cur.sarea = SpriteArea - f0SA; cur.tarea = TileArea - f0TA;
		}
		public static void PresentBegin() { pStart = Now; }
		public static void PresentEnd() { cur.present = Now - pStart; }

		public static void Screenshot(Graphics.GraphicsDevice gd)
		{
			if (!WantScreenshot) return;
			WantScreenshot = false;
			try {
				int w = gd.PresentationParameters.BackBufferWidth, h = gd.PresentationParameters.BackBufferHeight;
				var data = new Color[w * h];
				gd.GetBackBufferData(data);
				WritePam(Path.Combine(OutDir, ScreenshotName + "-backbuffer.pam"), data, w, h);
				ExtraDump?.Invoke(OutDir);
			}
			catch (Exception e) { Console.WriteLine("[renderbench] screenshot failed: " + e); }
		}

		public static void WritePam(string path, Color[] data, int w, int h)
		{
			using var fs = new FileStream(path, FileMode.Create);
			var hdr = Encoding.ASCII.GetBytes($"P7\nWIDTH {w}\nHEIGHT {h}\nDEPTH 4\nMAXVAL 255\nTUPLTYPE RGB_ALPHA\nENDHDR\n");
			fs.Write(hdr, 0, hdr.Length);
			var buf = new byte[w * h * 4];
			for (int i = 0; i < w * h; i++) {
				buf[i * 4] = data[i].R; buf[i * 4 + 1] = data[i].G; buf[i * 4 + 2] = data[i].B; buf[i * 4 + 3] = data[i].A;
			}
			fs.Write(buf, 0, buf.Length);
		}

		static string F(double v) => v.ToString("0.#####", CultureInfo.InvariantCulture);

		public static void Dump(string meta)
		{
			Directory.CreateDirectory(OutDir);
			var sb = new StringBuilder();
			sb.AppendLine("frame,phase,render_count,light_state,tick_ms,update_ms,draw_ms,finish_ms,present_ms,light_ms,draw_calls,prims,sprites,tile_quads,rt_switches,clears,sprite_area_px,tile_area_px");
			for (int i = 0; i < frames.Count; i++) {
				var r = frames[i];
				sb.Append(i).Append(',').Append(r.phase).Append(',').Append(r.tag).Append(',').Append(r.lstate).Append(',')
					.Append(F(r.tick)).Append(',').Append(F(r.update)).Append(',').Append(F(r.draw)).Append(',').Append(F(r.finish)).Append(',')
					.Append(F(r.present)).Append(',').Append(F(r.light)).Append(',').Append(r.draws).Append(',').Append(r.prims).Append(',')
					.Append(r.sprites).Append(',').Append(r.tq).Append(',').Append(r.rts).Append(',').Append(r.clears).Append(',')
					.Append(F(r.sarea)).Append(',').Append(F(r.tarea)).Append('\n');
			}
			File.WriteAllText(Path.Combine(OutDir, "frames.csv"), sb.ToString());

			var s = new StringBuilder();
			s.AppendLine("phase,kind,id,name,calls,total_ms,mean_ms_per_call,sprites,tile_quads,draw_calls,area_px");
			for (int ph = 1; ph <= 2; ph++) {
				for (int i = 0; i < NSEG; i++) {
					if (segN[ph, i] > 0)
						s.AppendLine($"{ph},seg,{i},\"{SegNames[i]}\",{segN[ph, i]},{F(segMs[ph, i])},{F(segMs[ph, i] / segN[ph, i])},{F(segSprites[ph, i])},{F(segTileQ[ph, i])},{F(segDraws[ph, i])},{F(segArea[ph, i])}");
				}
				for (int i = 0; i <= NSEG; i++) {
					if (gapN[ph, i] > 0)
						s.AppendLine($"{ph},gap_after,{i},\"{(i == NSEG ? "frame start" : SegNames[i])}\",{gapN[ph, i]},{F(gapMs[ph, i])},{F(gapMs[ph, i] / gapN[ph, i])},{F(gapSprites[ph, i])},{F(gapTileQ[ph, i])},{F(gapDraws[ph, i])},{F(gapArea[ph, i])}");
				}
				string[] dn = { "Drawing Solid Tiles", "Drawing Non-Solid Tiles", "Drawing Wall Tiles", "Drawing Underground Background", "Drawing Water Tiles", "Drawing Black Tiles" };
				for (int i = 0; i < 10; i++)
					if (drawTimeN[ph, i] > 0)
						s.AppendLine($"{ph},drawtime,{i},\"{(i < dn.Length ? dn[i] : "draw " + i)}\",{drawTimeN[ph, i]},{F(drawTimeMs[ph, i])},{F(drawTimeMs[ph, i] / drawTimeN[ph, i])},,,,");
				string[] ln = { "init", "MinimapUpdate", "ExportMetrics", "Scan", "Blur+Present" };
				for (int i = 1; i < 5; i++)
					if (lightN[ph, i] > 0)
						s.AppendLine($"{ph},lighting,{i},\"{ln[i]}\",{lightN[ph, i]},{F(lightMs[ph, i])},{F(lightMs[ph, i] / lightN[ph, i])},,,,");
			}
			File.WriteAllText(Path.Combine(OutDir, "segments.csv"), s.ToString());
			File.WriteAllText(Path.Combine(OutDir, "meta.txt"), $"gl_vendor={GlVendor}\ngl_renderer={GlRenderer}\ngl_version={GlVersion}\n" + meta);
			Console.WriteLine("[renderbench] wrote " + OutDir);
		}
	}
}
