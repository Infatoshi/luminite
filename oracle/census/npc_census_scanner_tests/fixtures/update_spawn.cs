namespace ScannerFixtures;

public sealed class RuntimeNpc
{
	public bool active;
	public bool replaceable;
	public int frame;

	public static void SpawnNPC(RuntimeNpc[] slots, bool enabled)
	{
		if (!enabled)
			return;

		int slot = NewNPC(slots, 1, 0);
		if (slot == 200)
			return;

		slots[slot].active = true;
	}

	public static int NewNPC(RuntimeNpc[] slots, int type, int start)
	{
		int slot = GetAvailableNPCSlot(slots, type, start);
		if (slot >= 0) {
			slots[slot] = new RuntimeNpc { active = true };
			return slot;
		}
		return 200;
	}

	public static int GetAvailableNPCSlot(RuntimeNpc[] slots, int type, int start)
	{
		for (int i = start; i < slots.Length; i++) {
			if (!slots[i].active)
				return i;
		}
		for (int i = start; i < slots.Length; i++) {
			if (slots[i].replaceable)
				return i;
		}
		return -1;
	}

	public void UpdateNPC(bool collide)
	{
		if (!active)
			return;
		AI();
		if (collide)
			Collision();
		FindFrame();
		CheckActive();
	}

	private void AI() { }
	private void Collision() { }
	private void FindFrame() { frame++; }
	private void CheckActive() { if (frame > 4) active = false; }
}

public sealed class RuntimeMain
{
	public void DoUpdateInWorld(RuntimeNpc[] slots, bool spawn)
	{
		RuntimeNpc.SpawnNPC(slots, spawn);
		for (int i = 0; i < slots.Length; i++)
			slots[i].UpdateNPC(i % 2 == 0);
	}
}
