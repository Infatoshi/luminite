namespace ScannerFixtures;

public static class NPCID
{
	public const short BlueSlime = 1;
	public const short GreenSlime = 1;
	public const short DemonEye = 2;
	public const short Zombie = 3;
	public static readonly short Count = 4;
}

public sealed class DefaultsWorld
{
	public static bool Remix;
}

public sealed class DefaultsNpc
{
	public int type;
	public int netID;
	public int aiStyle;

	public void SetDefaults(int Type)
	{
		if (Type < 0) {
			netID = Type;
			Type = NPCID.BlueSlime;
		}

		type = Type;
		switch (type) {
			case NPCID.BlueSlime:
				aiStyle = 1;
				break;
			case NPCID.DemonEye:
				aiStyle = 2;
				break;
			default:
				aiStyle = 0;
				break;
		}

		if ((type >= NPCID.DemonEye &&
		     type <= NPCID.Zombie) && DefaultsWorld.Remix)
			aiStyle = 99;

		netID = type;
	}
}
