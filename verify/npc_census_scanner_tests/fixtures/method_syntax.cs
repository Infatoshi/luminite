using System;

namespace ScannerFixtures;

public sealed class MethodSyntax
{
	public int Block(int value)
	{
		string braces = "{ not a body }";
		string verbatim = @"{{ still text }}";
		string interpolated = $"value={value}:{{literal}}";
		string raw = $$"""raw {{{value}}} and { braces }""";
		// A comment with } must not close the method.
		/* A comment with { must not open a method. */
		int Local(int input) => input + braces.Length;
		Func<int, int> lambda = item => Local(item) + raw.Length;
		return lambda(value) + verbatim.Length + interpolated.Length;
	}

	public int Expression(int value) => value + 1;

	public int Property
	{
		get => 7;
		private set { _field = value; }
	}

	private int _field;
}
