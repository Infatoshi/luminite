namespace ScannerFixtures;

public sealed class Left
{
	public int Run(int value) => value;
}

public sealed class Right
{
	public int Run(string value) => value.Length;
}

public static class CallExtensions
{
	public static int Twice(this Left receiver, int value) => receiver.Run(value) * 2;
}

public sealed class CallsAndFields
{
	private int field;
	private int inputField;
	private int outputField;
	public int Property { get; set; }

	public int Execute(Left left, Right right, in int input, out int output)
	{
		field = left.Run(input);
		field += right.Run("x");
		Property = left.Twice(field);
		inputField = input;
		Mutate(ref field, out outputField, in inputField);
		output = outputField;
		return field + Property;
	}

	private static void Mutate(ref int target, out int output, in int input)
	{
		target++;
		output = target + input;
	}
}
