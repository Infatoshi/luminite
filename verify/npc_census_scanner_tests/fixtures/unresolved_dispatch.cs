using System;
using System.Reflection;

namespace ScannerFixtures;

public interface IAction
{
	void Run();
}

public class OpenBase
{
	public virtual void Run() { }
}

public sealed class ClosedOverride : OpenBase
{
	public override void Run() { }
}

public sealed class UnresolvedDispatch
{
	public void Execute(OpenBase open, IAction action, Action callback, dynamic dynamicTarget, MethodInfo reflected)
	{
		open.Run();
		action.Run();
		callback();
		dynamicTarget.Run();
		reflected.Invoke(this, null);
	}
}
