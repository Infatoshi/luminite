// luminite arena driver for the client-mod build (arena lane; out/client-arena
// only). Plays a PufferLib-trained arena policy live inside the real
// tModLoader client instead of a tape, the way stardust/arena/real_eval.c
// plays it on the CPU tick, so a policy can be scored on the real game.
//
// Built by stardust/client/build.sh: the client-mod tree (cs/client-mod/rebuild.sh)
// in its own work dir plus this file and five hook lines in the
// copied LuminiteClient.cs (stardust/client/hooks.py). The client lane's
// sources are not edited.
//
// client.conf keys (run.sh NAME RUN arena_policy=... ...):
//   arena_policy   PufferLib checkpoint (float32, default MinGRU net)
//   arena_hidden, arena_layers   net shape (default 256, 4)
//   arena_seed     Main.rand seed (real_eval: seed0 + episode)
//   arena_greedy   1: argmax actions; 0: sampled (default)
//   arena_steps    steps per episode (default 1000; 4 ticks a step)
//   arena_fence    tiles from the world spawn (tick_env --fence)
//   arena_fence_x  the fence centre tile column, 0 = the world spawn (tick_env --fence-x)
//   arena_battle   1: a Battle Potion buff at the start (tick_env --battle)
//   arena_spawns   0: no natural NPC spawning (tick_env --spawns 0, oracle
//                  strip 0112's LuminiteTickTape.ArenaSpawnsOff)
//   arena_boss     the boss NPC type for arena_king (default 50; 4 the Eye)
//   arena_king     1: the King Slime arena (tick_env --king; run on the
//                  arena-ks scenario): NPC.unlockedSlimeBlueSpawn set at the
//                  start, the episode ends when no King Slime is left
//   arena_out      result file (one JSON line)
//   arena_px       1: a pixel-observation policy (the -DTG_PX_OBS trainer):
//                  the head, 64x36x7 from the client's own light map and
//                  entities (stardust/arena/arena_obs_px.h), the tail end
//   arena_dump_obs file: the observations of every step (float32)
//   arena_selftest_obs / arena_selftest_out: forward the observations in
//                  the first file and write the logits (float32), then quit
// tick_env's arena edits are applied the same way: cuttable tiles cleared at
// the start, critters despawned after NPC.SpawnNPC and after each tick, world
// tile updates at rate 0, the fence clamp after each tick.
using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using Microsoft.Xna.Framework;
using Terraria.ID;
using Terraria.ModLoader;

namespace Terraria;

internal static class LuminiteArena
{
	const int GridW = 21, GridH = 15, Npcs = 6, Items = 4;
	internal const int Obs = 11 + GridW * GridH + Npcs * 5 + Items * 3 + 3 + 5 + 3;
	const int PxW = 64, PxH = 36, PxC = 7, PxN = PxW * PxH * PxC, PxObs = 11 + PxN + 11;
	static int _px;
	static float[] _pxo;
	static readonly int[] ActSizes = { 3, 2, 2, 9 };

	internal static bool On;
	internal static int Seed;
	static Dictionary<string, string> _kv;
	static Net _net;
	static int _greedy, _steps, _fence, _fence_x, _battle, _king, _boss = 50;
	static bool _won;
	static ulong _rng;
	static readonly int[] _act = new int[5];
	static readonly float[] _obs = new float[Obs];
	static int _step, _ticks;
	static float _kills, _hits, _dealt, _taken;
	static readonly int[] _npcLife = new int[200], _npcType = new int[200];
	static readonly bool[] _npcLive = new bool[200];
	static int _life;
	static bool _dead;
	static string _out;
	static FileStream _dump;
	static readonly System.Diagnostics.Stopwatch _sw = new System.Diagnostics.Stopwatch();

	/* Called by LuminiteClient.ReadClientConf (hook) with the client.conf keys. */
	internal static void Configure(Dictionary<string, string> kv)
	{
		_kv = kv;
		if (kv.TryGetValue("arena_selftest_obs", out string st)) {
			SelfTest(st, kv["arena_selftest_out"]);
			Environment.Exit(0);
		}
		if (!kv.TryGetValue("arena_policy", out string pol))
			return;
		On = true;
		_px = Int("arena_px", 0);
		if (_px != 0)
			_pxo = new float[PxObs];
		_net = new Net(pol, _px != 0 ? PxObs : Obs, Int("arena_hidden", 256), Int("arena_layers", 4));
		Seed = Int("arena_seed", 1);
		_greedy = Int("arena_greedy", 0);
		_steps = Int("arena_steps", 1000);
		_fence = Int("arena_fence", 0);
		_fence_x = Int("arena_fence_x", 0);
		_battle = Int("arena_battle", 0);
		_king = Int("arena_king", 0);
		_boss = Int("arena_boss", 50);
		if (_kv.ContainsKey("arena_boss"))
			_king = 1;
		_out = kv.TryGetValue("arena_out", out string o) ? o : null;
		if (kv.TryGetValue("arena_dump_obs", out string d))
			_dump = File.Create(d);
		/* real_eval.c run_episode's sampling stream. */
		_rng = ((ulong)(uint)Seed + 1UL) * 0x9E3779B97F4A7C15UL ^ 0xD1B54A32D192ED03UL;
		if (_rng == 0)
			_rng = 1;
	}

	static int Int(string k, int def) => _kv.TryGetValue(k, out string v) ? int.Parse(v, CultureInfo.InvariantCulture) : def;

	/* After the scenario restore, before tick 1 (tick_env te_setup / --battle). */
	internal static void Start()
	{
		if (!On)
			return;
		Player p = Main.player[Main.myPlayer];
		p.releaseUseItem = true;
		int cleared = 0;
		for (int x = 0; x < Main.maxTilesX; x++)
			for (int y = 0; y < Main.maxTilesY; y++) {
				Tile t = Main.tile[x, y];
				if (t.HasTile && t.TileType < TileID.Count && Main.tileCut[t.TileType]) {
					t.HasTile = false;
					t.TileType = 0;
					t.TileFrameX = 0;
					t.TileFrameY = 0;
					cleared++;
				}
			}
		LuminiteTickTape.ArenaSpawnsOff = Int("arena_spawns", 1) == 0;
		if (_king != 0 && _boss == NPCID.KingSlime)
			NPC.unlockedSlimeBlueSpawn = true; /* tick_env --king (pin_identity) */
		if (_battle != 0) {
			/* tick_env gives every player slot the buff (inactive ones too). */
			for (int pi = 0; pi < Main.player.Length; pi++) {
				Player q = Main.player[pi];
				for (int b = 0; b < q.buffType.Length; b++)
					if (q.buffType[b] <= 0 || q.buffTime[b] <= 0) {
						q.buffType[b] = 13; /* BuffID.Battle */
						q.buffTime[b] = 25200;
						break;
					}
			}
		}
		if (_px != 0) {
			/* The port's light maps start empty after the restore
			 * (light.c tr_light_reset); the client's still hold the warmup
			 * frames' light until the first Present. The observation reads
			 * the active map, so empty both maps as LightingEngine.Clear. */
			var eng = (Terraria.Graphics.Light.ILightingEngine)typeof(Lighting)
				.GetField("_activeEngine", System.Reflection.BindingFlags.Static | System.Reflection.BindingFlags.NonPublic).GetValue(null);
			eng.Clear();
		}
		Console.WriteLine("[luminite-arena] start seed " + Seed + " cleared " + cleared + " cut tiles");
		TrackInit();
		_sw.Start();
	}

	/* Before tick i + 1's player update (LuminiteClient.PreUpdatePlayers):
	 * every fourth tick observe and act (frame skip 4), every tick rebuild
	 * the tape line from the held action (tick_env make_action). */
	internal static LuminiteTickTape.ActionLine Act(int i)
	{
		if (i % 4 == 0) {
			Observe(_obs);
			float[] o = _obs;
			if (_px != 0) {
				ObservePx(_obs, _pxo);
				o = _pxo;
			}
			if (_dump != null) {
				var buf = new byte[o.Length * 4];
				Buffer.BlockCopy(o, 0, buf, 0, buf.Length);
				_dump.Write(buf, 0, buf.Length);
			}
			float[] outv = _net.Forward(o);
			Sample(outv);
			_act[4] = 0;
		}
		return MakeAction(i);
	}

	/* After tick `done` (LuminiteClient.PostUpdateEverything). Returns true to
	 * end the episode (death or the step budget). */
	internal static bool After(int done)
	{
		if (!On)
			return false;
		Fence();
		Despawn();
		_ticks = done;
		TrackStep();
		Player p = Main.player[Main.myPlayer];
		if (p.dead || p.statLife <= 0)
			_dead = true;
		if (done % 4 == 0)
			_step = done / 4;
		bool kingGone = false;
		if (_king != 0 && !_dead) {
			/* tick_env te_king_gone; a win when one died rather than despawned. */
			kingGone = true;
			for (int q = 0; q < 200; q++)
				if (Main.npc[q].active && BossPart(Main.npc[q].type))
					kingGone = false;
			if (kingGone)
				for (int q = 0; q < 200; q++)
					if (BossPart(Main.npc[q].type) && Main.npc[q].life <= 0)
						_won = true;
		}
		bool end = _dead || kingGone || done >= _steps * 4;
		if (end) {
			if ((_dead || kingGone) && done % 4 != 0)
				_step = done / 4 + 1;
			Report();
		}
		return end;
	}

	static void Report()
	{
		string line = string.Format(CultureInfo.InvariantCulture,
			"{{\"seed\": {0}, \"steps\": {1}, \"ticks\": {2}, \"kills\": {3}, \"hits\": {4}, \"dealt\": {5}, \"taken\": {6}, \"dead\": {7}, \"won\": {8}, \"king_left\": {9:F4}, \"secs\": {10:F1}}}",
			Seed, _step, _ticks, _kills, _hits, _dealt, _taken, _dead ? 1 : 0, _won ? 1 : 0, KingLeft(), _sw.Elapsed.TotalSeconds);
		Console.WriteLine("[luminite-arena] " + line);
		if (_out != null)
			File.WriteAllText(_out, line + "\n");
		_dump?.Dispose();
		_dump = null;
	}

	static float KingLeft()
	{
		for (int q = 0; q < 200; q++)
			if (Main.npc[q].active && BossPart(Main.npc[q].type) && Main.npc[q].lifeMax > 0)
				return (float)Main.npc[q].life / Main.npc[q].lifeMax;
		return 0f;
	}

	/* tick_env te_boss_part: the boss type, or any Eater of Worlds segment. */
	static bool BossPart(int type) => type == _boss || (_boss == 13 && type >= 13 && type <= 15);

	static bool IsMonster(NPC n) => n.active && !n.townNPC && !n.friendly && n.catchItem == 0 && n.lifeMax > 1;

	/* tick_env te_fence. */
	static void Fence()
	{
		if (_fence <= 0)
			return;
		Player p = Main.player[Main.myPlayer];
		int cx = _fence_x > 0 ? _fence_x : Main.spawnTileX;
		float lo = (cx - _fence) * 16f;
		float hi = (cx + _fence) * 16f;
		if (p.position.X < lo)
			p.position.X = lo;
		if (p.position.X > hi)
			p.position.X = hi;
	}

	/* tick_env --arena 1: critters out (after NPC.SpawnNPC and after the tick). */
	internal static void Despawn()
	{
		if (!On)
			return;
		for (int q = 0; q < 200; q++)
			if (Main.npc[q].active && Main.npc[q].catchItem > 0) {
				if (_kv.ContainsKey("arena_trace"))
					Console.WriteLine("[luminite-arena] despawn tick " + LuminiteClient.Done + " npc " + q + " type " + Main.npc[q].type);
				Main.npc[q].active = false;
			}
	}

	static void TrackInit()
	{
		for (int i = 0; i < 200; i++) {
			NPC n = Main.npc[i];
			_npcLive[i] = n.active;
			_npcLife[i] = n.life;
			_npcType[i] = n.type;
		}
		_life = Main.player[Main.myPlayer].statLife;
	}

	/* tick_env track_step. */
	static void TrackStep()
	{
		for (int i = 0; i < 200; i++) {
			NPC n = Main.npc[i];
			if (_npcLive[i] && !n.townNPC && !n.friendly && n.catchItem == 0) {
				if (n.active && n.type == _npcType[i] && n.life < _npcLife[i]) {
					_dealt += _npcLife[i] - n.life;
					_hits += 1f;
				} else if (!n.active && _npcLife[i] > 0 && n.life <= 0) {
					// A kill, one-hit kills from full life included (tick_env track_step).
					_dealt += _npcLife[i];
					_kills += 1f;
					_hits += 1f;
				}
			}
			_npcLive[i] = n.active;
			_npcLife[i] = n.life;
			_npcType[i] = n.type;
		}
		Player p = Main.player[Main.myPlayer];
		if (p.statLife < _life)
			_taken += _life - p.statLife;
		_life = p.statLife;
	}

	static float Clamp(float v, float lo, float hi) => v < lo ? lo : (v > hi ? hi : v);

	/* tick_env observe. */
	internal static void Observe(float[] obs)
	{
		Player p = Main.player[Main.myPlayer];
		float cx = p.position.X + p.width * 0.5f;
		float cy = p.position.Y + p.height * 0.5f;
		int tx = (int)(cx / 16f), ty = (int)(cy / 16f);
		int o = 0;
		obs[o++] = Clamp(p.velocity.X / 8f, -2f, 2f);
		obs[o++] = Clamp(p.velocity.Y / 8f, -2f, 2f);
		obs[o++] = p.statLifeMax2 > 0 ? (float)p.statLife / p.statLifeMax2 : 0f;
		obs[o++] = p.direction;
		obs[o++] = p.velocity.Y == 0f ? 1f : 0f;
		obs[o++] = p.itemAnimation > 0 ? 1f : 0f;
		obs[o++] = p.releaseUseItem ? 1f : 0f;
		obs[o++] = Clamp(p.itemAnimation / 30f, 0f, 1f);
		int reach = o;
		obs[o++] = 0f;
		obs[o++] = 1f;
		obs[o++] = p.selectedItem == 0 ? 1f : 0f;
		for (int i = 0; i < 200; i++) {
			NPC n = Main.npc[i];
			if (!IsMonster(n))
				continue;
			float dx = n.position.X + n.width * 0.5f - cx, dy = n.position.Y + n.height * 0.5f - cy;
			float d = MathF.Sqrt(dx * dx + dy * dy) / 16f;
			if (d < 2.5f)
				obs[reach] = 1f;
			if (d / 50f < obs[reach + 1])
				obs[reach + 1] = d / 50f;
		}
		for (int j = 0; j < GridH; j++)
			for (int i = 0; i < GridW; i++) {
				int x = tx - GridW / 2 + i, y = ty - GridH / 2 + j;
				float v = 0f;
				if (x < 0 || y < 0 || x >= Main.maxTilesX || y >= Main.maxTilesY) {
					v = 1f;
				} else {
					Tile t = Main.tile[x, y];
					if (t.HasTile) {
						int tt = t.TileType;
						if (tt < 699 && Main.tileSolid[tt])
							v = Main.tileSolidTop[tt] ? 0.5f : 1f;
						else
							v = 0.1f;
					} else if (t.LiquidAmount > 0) {
						v = -0.5f;
					}
				}
				obs[o++] = v;
			}
		var bestD = new float[Npcs];
		var bestI = new int[Npcs];
		for (int k = 0; k < Npcs; k++) { bestD[k] = 1e9f; bestI[k] = -1; }
		float nearest = 1e9f, nhx = 0f, nhy = 0f;
		for (int i = 0; i < 200; i++) {
			NPC n = Main.npc[i];
			if (!n.active)
				continue;
			float dx = n.position.X + n.width * 0.5f - cx, dy = n.position.Y + n.height * 0.5f - cy;
			float d = MathF.Sqrt(dx * dx + dy * dy);
			if (IsMonster(n) && d < nearest) {
				nearest = d;
				nhx = dx;
				nhy = dy;
			}
			Insert(bestD, bestI, d, i);
		}
		for (int k = 0; k < Npcs; k++) {
			if (bestI[k] >= 0 && bestD[k] < 800f) {
				NPC n = Main.npc[bestI[k]];
				obs[o++] = (n.position.X + n.width * 0.5f - cx) / 800f;
				obs[o++] = (n.position.Y + n.height * 0.5f - cy) / 800f;
				obs[o++] = n.lifeMax > 0 ? (float)n.life / n.lifeMax : 0f;
				obs[o++] = IsMonster(n) ? 1f : 0f;
				obs[o++] = 1f;
			} else {
				for (int q = 0; q < 5; q++)
					obs[o++] = 0f;
			}
		}
		var bd = new float[Items];
		var bi = new int[Items];
		for (int k = 0; k < Items; k++) { bd[k] = 1e9f; bi[k] = -1; }
		for (int i = 0; i < 400; i++) {
			Item it = Main.item[i];
			if (!it.active)
				continue;
			float dx = it.position.X - cx, dy = it.position.Y - cy;
			Insert(bd, bi, MathF.Sqrt(dx * dx + dy * dy), i);
		}
		for (int k = 0; k < Items; k++) {
			if (bi[k] >= 0 && bd[k] < 800f) {
				Item it = Main.item[bi[k]];
				obs[o++] = (it.position.X - cx) / 800f;
				obs[o++] = (it.position.Y - cy) / 800f;
				obs[o++] = 1f;
			} else {
				obs[o++] = 0f; obs[o++] = 0f; obs[o++] = 0f;
			}
		}
		obs[o++] = Main.dayTime ? 1f : 0f;
		obs[o++] = (float)Math.Sin(Main.time / 54000.0 * 3.14159265);
		obs[o++] = (float)Math.Cos(Main.time / 54000.0 * 3.14159265);
		float coins = 0, gel = 0, dirt = 0, stone = 0, wood = 0;
		for (int k = 0; k < 59; k++) {
			Item it = p.inventory[k];
			if (it.type <= 0 || it.stack <= 0)
				continue;
			float s = it.stack;
			switch (it.type) {
			case 71: coins += s; break;
			case 72: coins += s * 100f; break;
			case 73: coins += s * 10000f; break;
			case 74: coins += s * 1000000f; break;
			case 23: gel += s; break;
			case 2: dirt += s; break;
			case 3: stone += s; break;
			case 9: wood += s; break;
			}
		}
		obs[o++] = gel / (gel + 20f);
		obs[o++] = dirt / (dirt + 50f);
		obs[o++] = stone / (stone + 50f);
		obs[o++] = wood / (wood + 50f);
		obs[o++] = coins / (coins + 1000f);
		obs[o++] = nearest < 1e8f ? Clamp(nhx / 1600f, -4f, 4f) : 0f;
		obs[o++] = nearest < 1e8f ? Clamp(nhy / 1600f, -4f, 4f) : 0f;
		obs[o++] = nearest < 1e8f ? 1f : 0f;
	}

	static Terraria.Graphics.Light.ILightingEngine _engine;

	static bool Covers(Vector2 p, int w, int h, int x, int y)
	{
		float tx = x * 16, ty = y * 16;
		return p.X < tx + 16f && p.X + w > tx && p.Y < ty + 16f && p.Y + h > ty;
	}

	/* stardust/arena/arena_obs_px.h (real_eval.c re_obs_px) on the client:
	 * the light from the client's lighting engine (LightingEngine.GetColor,
	 * the active map of the last Present). */
	static void ObservePx(float[] vec, float[] o)
	{
		if (_engine == null)
			_engine = (Terraria.Graphics.Light.ILightingEngine)typeof(Lighting)
				.GetField("_activeEngine", System.Reflection.BindingFlags.Static | System.Reflection.BindingFlags.NonPublic).GetValue(null);
		Player p = Main.player[Main.myPlayer];
		int cx = (int)((p.position.X + p.width * 0.5f) / 16f);
		int cy = (int)((p.position.Y + p.height * 0.5f) / 16f);
		for (int k = 0; k < 11; k++)
			o[k] = vec[k];
		for (int k = 0; k < 11; k++)
			o[11 + PxN + k] = vec[Obs - 11 + k];
		for (int j = 0; j < PxH; j++)
			for (int i = 0; i < PxW; i++) {
				int c = 11 + (j * PxW + i) * PxC;
				int x = cx - PxW / 2 + i, y = cy - PxH / 2 + j;
				Vector3 lc = _engine.GetColor(x, y);
				float lum = (lc.X + lc.Y + lc.Z) / 3f, tile = 0f, wall = 0f, npc = 0f, fp = 0f, hp = 0f, pl = 0f;
				if (lum > 1f)
					lum = 1f;
				if (x >= 0 && y >= 0 && x < Main.maxTilesX && y < Main.maxTilesY) {
					Tile t = Main.tile[x, y];
					if (t.HasTile && !t.IsActuated)
						tile = t.TileType + 1;
					wall = t.WallType;
				}
				for (int k = 0; k < 200; k++) {
					NPC n = Main.npc[k];
					if (n.active && !n.friendly && n.lifeMax > 0 && Covers(n.position, n.width, n.height, x, y)) {
						float f = (float)n.life / n.lifeMax;
						if (f > npc)
							npc = f;
					}
				}
				for (int k = 0; k < 1000; k++) {
					Projectile q = Main.projectile[k];
					if (q.active && Covers(q.position, q.width, q.height, x, y)) {
						if (q.friendly)
							fp = 1f;
						if (q.hostile)
							hp = 1f;
					}
				}
				if (Covers(p.position, p.width, p.height, x, y))
					pl = 1f;
				o[c] = 0.44f * lum;
				o[c + 1] = tile * (1.0f / 700.0f);
				o[c + 2] = wall * (1.0f / 350.0f);
				o[c + 3] = npc;
				o[c + 4] = fp;
				o[c + 5] = hp;
				o[c + 6] = pl;
			}
	}

	static void Insert(float[] bd, int[] bi, float d, int i)
	{
		for (int k = 0; k < bd.Length; k++)
			if (d < bd[k]) {
				for (int m = bd.Length - 1; m > k; m--) { bd[m] = bd[m - 1]; bi[m] = bi[m - 1]; }
				bd[k] = d;
				bi[k] = i;
				return;
			}
	}

	/* tick_env make_action as a tape line (LuminiteTickTape.ActionLine). */
	static LuminiteTickTape.ActionLine MakeAction(int tick)
	{
		Player p = Main.player[Main.myPlayer];
		float cx = p.position.X + p.width * 0.5f, cy = p.position.Y + p.height * 0.5f;
		float tx, ty = 0f;
		int aim = _act[3];
		if (aim == 8) {
			float best = 1e18f;
			tx = p.direction * 48f;
			for (int i = 0; i < 200; i++) {
				NPC n = Main.npc[i];
				if (!IsMonster(n))
					continue;
				float dx = n.position.X + n.width * 0.5f - cx, dy = n.position.Y + n.height * 0.5f - cy;
				if (dx * dx + dy * dy < best) {
					best = dx * dx + dy * dy;
					tx = dx;
					ty = dy;
				}
			}
		} else {
			float[,] dirs = { { 1, 0 }, { 0.7071f, 0.7071f }, { 0, 1 }, { -0.7071f, 0.7071f }, { -1, 0 }, { -0.7071f, -0.7071f }, { 0, -1 }, { 0.7071f, -0.7071f } };
			aim &= 7;
			tx = dirs[aim, 0] * 48f;
			ty = dirs[aim, 1] * 48f;
		}
		return new LuminiteTickTape.ActionLine {
			Tick = tick,
			Left = _act[0] == 1,
			Right = _act[0] == 2,
			Jump = _act[1] != 0,
			Use = _act[2] != 0,
			MouseX = (int)(cx + tx),
			MouseY = (int)(cy + ty),
			SelectedItem = 0,
		};
	}

	/* eval_net.h en_act. */
	static void Sample(float[] lg)
	{
		int off = 0;
		for (int k = 0; k < ActSizes.Length; k++) {
			int A = ActSizes[k];
			float mx = lg[off];
			int best = 0;
			for (int a = 1; a < A; a++)
				if (lg[off + a] > mx) { mx = lg[off + a]; best = a; }
			if (_greedy != 0) {
				_act[k] = best;
			} else {
				float sum = 0f, cum = 0f;
				float u = Uniform();
				int pick = A - 1;
				for (int a = 0; a < A; a++)
					sum += MathF.Exp(lg[off + a] - mx);
				float lse = mx + MathF.Log(sum);
				for (int a = 0; a < A; a++) {
					cum += MathF.Exp(lg[off + a] - lse);
					if (u < cum) { pick = a; break; }
				}
				_act[k] = pick;
			}
			off += A;
		}
	}

	static ulong RngNext()
	{
		ulong x = _rng;
		x ^= x >> 12;
		x ^= x << 25;
		x ^= x >> 27;
		_rng = x;
		return x * 0x2545F4914F6CDD1DUL;
	}

	static float Uniform() => (RngNext() >> 40) * (1.0f / 16777216.0f);

	static void SelfTest(string obsPath, string outPath)
	{
		var kv = _kv;
		var net = new Net(kv["arena_policy"], Obs, Int("arena_hidden", 256), Int("arena_layers", 4));
		byte[] raw = File.ReadAllBytes(obsPath);
		int n = raw.Length / (Obs * 4);
		using var f = File.Create(outPath);
		var o = new float[Obs];
		for (int s = 0; s < n; s++) {
			Buffer.BlockCopy(raw, s * Obs * 4, o, 0, Obs * 4);
			float[] lg = net.Forward(o);
			var b = new byte[lg.Length * 4];
			Buffer.BlockCopy(lg, 0, b, 0, b.Length);
			f.Write(b, 0, b.Length);
		}
		Console.WriteLine("[luminite-arena] selftest " + n + " steps");
	}

	/* eval_net.h, bf16 mode (the default trainer's rollout forward). */
	sealed class Net
	{
		readonly int _obs, _h, _layers, _atn;
		readonly float[] _w;
		readonly int _enc, _dec;
		readonly int[] _gru;
		readonly float[] _state, _x, _hb, _comb, _out;

		internal Net(string path, int obs, int hidden, int layers)
		{
			_obs = obs; _h = hidden; _layers = layers;
			foreach (int a in ActSizes) _atn += a;
			byte[] raw = File.ReadAllBytes(path);
			long saved = (long)hidden * obs + (long)(_atn + 1) * hidden + (long)layers * 3 * hidden * hidden;
			if (raw.Length / 4 != saved)
				throw new Exception(path + " has " + raw.Length / 4 + " floats, the net needs " + saved);
			const int align = 8;
			long need = Align(Align(hidden * (long)obs, align) + (long)(_atn + 1) * hidden, align);
			for (int l = 0; l < layers; l++) need = Align(need + 3L * hidden * hidden, align);
			_w = new float[need + 8];
			Buffer.BlockCopy(raw, 0, _w, 0, raw.Length);
			for (long i = 0; i < need; i++) _w[i] = Bf16(_w[i]);
			long off = 0;
			_enc = (int)off; off = Align(off + (long)hidden * obs, align);
			_dec = (int)off; off = Align(off + (long)(_atn + 1) * hidden, align);
			_gru = new int[layers];
			for (int l = 0; l < layers; l++) { _gru[l] = (int)off; off = Align(off + 3L * hidden * hidden, align); }
			_state = new float[layers * hidden];
			_x = new float[Math.Max(obs, hidden)];
			_hb = new float[hidden];
			_comb = new float[3 * hidden];
			_out = new float[_atn + 1];
		}

		static long Align(long n, int a) => (n + a - 1) / a * a;

		static float Bf16(float f)
		{
			uint u = BitConverter.SingleToUInt32Bits(f);
			if ((u & 0x7f800000u) == 0x7f800000u) {
				if ((u & 0x007fffffu) != 0)
					u |= 0x00400000u;
			} else {
				u += 0x7fffu + ((u >> 16) & 1u);
			}
			return BitConverter.UInt32BitsToSingle(u & 0xffff0000u);
		}

		void Mm(float[] x, int w, float[] y, int inn, int outn)
		{
			for (int o = 0; o < outn; o++) {
				int r = w + o * inn;
				float s = 0f;
				for (int i = 0; i < inn; i++)
					s += x[i] * _w[r + i];
				y[o] = Bf16(s);
			}
		}

		static float Sig(float x)
		{
			float z = MathF.Exp(-MathF.Abs(x));
			return x >= 0f ? 1f / (1f + z) : z / (1f + z);
		}

		static float Lerp(float a, float b, float w)
		{
			float d = b - a;
			return MathF.Abs(w) < 0.5f ? a + w * d : b - d * (1f - w);
		}

		internal float[] Forward(float[] obs)
		{
			int H = _h;
			for (int i = 0; i < _obs; i++) _x[i] = Bf16(obs[i]);
			Mm(_x, _enc, _hb, _obs, H);
			Array.Copy(_hb, _x, H);
			for (int l = 0; l < _layers; l++) {
				int s = l * H;
				Mm(_x, _gru[l], _comb, H, 3 * H);
				for (int h = 0; h < H; h++) {
					float hid = _comb[h], gate = _comb[H + h], hw = _comb[2 * H + h], st = _state[s + h];
					float z = Sig(gate);
					float ht = hid >= 0f ? hid + 0.5f : Sig(hid);
					float o = Lerp(st, ht, z);
					float hs = Sig(hw);
					_hb[h] = Bf16(hs * o + (1f - hs) * _x[h]);
					_state[s + h] = Bf16(o);
				}
				Array.Copy(_hb, _x, H);
			}
			Mm(_x, _dec, _out, H, _atn + 1);
			return _out;
		}
	}
}

/* World tile updates at rate 0 (tick_env --tile-updates 0: phase_time.c
 * update_time_rate after UpdateTimeRate_Inner, i.e. ModifyTimeRate). The
 * critter despawn right after NPC.SpawnNPC is a hook line in the copied
 * Main.cs (hooks.py). */
internal sealed class LuminiteArenaSystem : ModSystem
{
	public override void ModifyTimeRate(ref double timeRate, ref double tileUpdateRate, ref double eventUpdateRate)
	{
		if (LuminiteArena.On)
			tileUpdateRate = 0;
	}
}
