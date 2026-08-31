using System;

namespace ScannerFixtures;

public class FixtureRandom
{
	public FixtureRandom(int seed) { }
	public virtual int Next() => 1;
	public virtual int Next(int max) => 1;
	public virtual int Next(int min, int max) => 1;
	public virtual double NextDouble() => 0.5;
}

public static class FixtureRandomExtensions
{
	public static float NextFloat(this FixtureRandom random) => (float)random.NextDouble();
	public static (float X, float Y) NextPair(this FixtureRandom random) => (random.NextFloat(), random.NextFloat());
}

public static class BaseMain
{
	[ThreadStatic]
	public static FixtureRandom rand = null!;
}

public static class TmlMain
{
	[ThreadStatic]
	private static FixtureRandom? backing;
	public static FixtureRandom rand {
		get => backing ??= new FixtureRandom(7);
		set => backing = value;
	}
}

public static class FixtureWorldGen
{
	private static int seed = 0;
	private static int liveSeed = -1;
	private static FixtureRandom? backing;
	public static FixtureRandom genRand {
		get {
			if (seed != liveSeed) {
				backing = new FixtureRandom(seed);
				liveSeed = seed;
			}
			return backing ??= new FixtureRandom(seed);
		}
	}
}

public sealed class RngSemantics
{
	public int Draw(bool enabled, int max)
	{
		FixtureRandom local = new FixtureRandom(11);
		int value = enabled && BaseMain.rand.Next(2) == 0 ? local.Next(max) : 0;
		value += TmlMain.rand.Next(FixtureWorldGen.genRand.Next(1, max), max);
		(float x, float y) = local.NextPair();
		TmlMain.rand = new FixtureRandom(value);
		return value + (int)x + (int)y;
	}
}
