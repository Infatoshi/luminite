using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Security.Cryptography;
using System.Text;
using System.Text.Json;
using System.Text.Json.Nodes;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;
using Microsoft.CodeAnalysis.FlowAnalysis;
using Microsoft.CodeAnalysis.Operations;
using Microsoft.CodeAnalysis.Text;

namespace NpcCensusScanner
{
	internal static class Program
	{
		private const int SchemaVersion = 2;
		private const int CfgSpanLimit = 200000;
		private const string Net80RefPack = "packs/Microsoft.NETCore.App.Ref/8.0.30/ref/net8.0";

		private static readonly UTF8Encoding Utf8 = new UTF8Encoding(encoderShouldEmitUTF8Identifier: false, throwOnInvalidBytes: true);

		private static readonly HashSet<string> RngApiNames = new HashSet<string>(StringComparer.Ordinal)
		{
			"Next", "NextBytes", "NextDouble", "NextFloat", "NextFloatDirection",
			"NextFromCollection", "NextFromList", "NextPair", "NextVector2Circular",
			"NextVector2CircularEdge", "NextVector2FromRectangle", "NextVector2Square",
			"NextVector2Unit", "RandomConsecutive", "RandomFloat", "RandomInt",
			"RandomNext", "RandomVector2", "RandomVector2D", "Sample", "SelectRandom", "SetSeed"
		};

		private static readonly HashSet<string> RngTypeNames = new HashSet<string>(StringComparer.Ordinal)
		{
			"FixtureRandom", "Random", "UnifiedRandom"
		};

		private static readonly HashSet<string> StreamMemberNames = new HashSet<string>(StringComparer.Ordinal)
		{
			"_genRand", "_rand", "backing", "genRand", "rand"
		};

		private static readonly HashSet<string> DefaultsMethodNames = new HashSet<string>(StringComparer.Ordinal)
		{
			"SetDefaults", "SetDefaultsFromNetId", "SetDefaults_ForNetId",
			"SetDefaultsKeepPlayerInteraction", "CloneDefaults"
		};

		private static readonly HashSet<string> TrackedFields = new HashSet<string>(StringComparer.Ordinal)
		{
			"type", "netID", "aiStyle"
		};

		private static readonly Dictionary<string, string> TypeAliases = new Dictionary<string, string>(StringComparer.Ordinal)
		{
			["bool"] = "System.Boolean",
			["byte"] = "System.Byte",
			["char"] = "System.Char",
			["decimal"] = "System.Decimal",
			["double"] = "System.Double",
			["float"] = "System.Single",
			["int"] = "System.Int32",
			["long"] = "System.Int64",
			["object"] = "System.Object",
			["sbyte"] = "System.SByte",
			["short"] = "System.Int16",
			["string"] = "System.String",
			["uint"] = "System.UInt32",
			["ulong"] = "System.UInt64",
			["ushort"] = "System.UInt16",
			["Color"] = "Microsoft.Xna.Framework.Color",
			["IEntitySource"] = "Terraria.DataStructures.IEntitySource",
			["NPCSpawnParams"] = "Terraria.NPCSpawnParams",
			["Stopwatch"] = "System.Diagnostics.Stopwatch",
			["Vector2"] = "Microsoft.Xna.Framework.Vector2",
		};

		private static int Main(string[] args)
		{
			string mode = null;
			string project = null;
			string policyPath = null;
			string dotnetPath = null;
			string outputPath = null;
			string repoPath = null;
			string caseName = null;
			string sourcePath = null;
			for (int i = 0; i < args.Length; i++)
			{
				string arg = args[i];
				if (arg == "production" || arg == "fixture")
				{
					mode = arg;
					continue;
				}
				if (i + 1 >= args.Length)
					return Fail("missing value for " + arg);
				string value = args[++i];
				switch (arg)
				{
					case "--mode":
						mode = value;
						break;
					case "--project":
						project = value;
						break;
					case "--policy":
						policyPath = value;
						break;
					case "--dotnet":
						dotnetPath = value;
						break;
					case "--output":
						outputPath = value;
						break;
					case "--repo":
						repoPath = value;
						break;
					case "--case":
						caseName = value;
						break;
					case "--source":
						sourcePath = value;
						break;
					default:
						return Fail("unknown argument " + arg);
				}
			}

			if (mode != "production" && mode != "fixture")
				return Fail("mode must be production or fixture");
			if (string.IsNullOrEmpty(policyPath) || string.IsNullOrEmpty(outputPath) || string.IsNullOrEmpty(dotnetPath))
				return Fail("policy, output, and dotnet are required");
			if (string.IsNullOrEmpty(repoPath))
				repoPath = Directory.GetCurrentDirectory();

			try
			{
				JsonObject result = mode == "production"
					? RunProduction(repoPath, project, policyPath, dotnetPath)
					: RunFixture(repoPath, policyPath, caseName, sourcePath, dotnetPath);
				byte[] utf8 = JsonSerializer.SerializeToUtf8Bytes(result);
				File.WriteAllBytes(outputPath, utf8);
				return 0;
			}
			catch (Exception ex)
			{
				Console.Error.WriteLine(ex.GetType().FullName + ": " + ex.Message);
				Console.Error.WriteLine(ex.StackTrace);
				return 1;
			}
		}

		private static int Fail(string message)
		{
			Console.Error.WriteLine(message);
			return 2;
		}

		private static JsonObject RunProduction(string repoPath, string projectId, string policyPath, string dotnetPath)
		{
			if (projectId != "base" && projectId != "tml")
				throw new InvalidOperationException("project must be base or tml");
			using JsonDocument policy = JsonDocument.Parse(File.ReadAllBytes(policyPath));
			ProjectCompilation compilation = CreateProjectCompilation(repoPath, projectId, policy.RootElement, DotnetRoot(dotnetPath));
			CensusResult census = Analyze(compilation, policy.RootElement, "production", projectId, emitUnresolved: false);
			JsonObject root = BuildOutput(census);
			root["mode"] = "production";
			root["project"] = projectId;
			root["status"] = "census_complete";
			root["schema_version"] = SchemaVersion;
			return root;
		}

		private static JsonObject RunFixture(string repoPath, string policyPath, string caseName, string sourcePath, string dotnetPath)
		{
			if (string.IsNullOrEmpty(caseName) || string.IsNullOrEmpty(sourcePath))
				throw new InvalidOperationException("fixture requires --case and --source");
			using JsonDocument policy = JsonDocument.Parse(File.ReadAllBytes(policyPath));
			ProjectCompilation compilation = CreateFixtureCompilation(repoPath, sourcePath, DotnetRoot(dotnetPath));
			CensusResult census = Analyze(compilation, policy.RootElement, "fixture", "fixture", emitUnresolved: true);
			JsonObject root = BuildOutput(census);
			root["mode"] = "fixture";
			root["case"] = caseName;
			root["schema_version"] = SchemaVersion;
			return root;
		}

		private static string DotnetRoot(string dotnetPath)
		{
			string full = Path.GetFullPath(dotnetPath);
			if (File.Exists(full))
				return Path.GetDirectoryName(full);
			return full;
		}

		private static ProjectCompilation CreateProjectCompilation(string repoRoot, string projectId, JsonElement policy, string dotnetRoot)
		{
			JsonElement scope = policy.GetProperty("scope").GetProperty(projectId);
			string projectPath = scope.GetProperty("project_path").GetString();
			List<string> sources = new List<string>();
			foreach (JsonElement item in scope.GetProperty("source_paths").EnumerateArray())
				sources.Add(item.GetString());
			CSharpParseOptions parseOptions = CreateParseOptions(projectId);
			MetadataReference[] references = LoadNet80References(dotnetRoot);
			return ParseSources(projectId, projectPath, repoRoot, sources, parseOptions, references);
		}

		private static ProjectCompilation CreateFixtureCompilation(string repoRoot, string sourcePath, string dotnetRoot)
		{
			string full = Path.GetFullPath(sourcePath);
			string relative;
			string repoFull = Path.GetFullPath(repoRoot);
			if (full.StartsWith(repoFull, StringComparison.Ordinal) && full.Length > repoFull.Length)
				relative = full.Substring(repoFull.Length).TrimStart(Path.DirectorySeparatorChar, Path.AltDirectorySeparatorChar).Replace('\\', '/');
			else
				relative = full.Replace('\\', '/');
			CSharpParseOptions parseOptions = new CSharpParseOptions(LanguageVersion.CSharp12, DocumentationMode.Parse, SourceCodeKind.Regular, Array.Empty<string>());
			return ParseSources("fixture", relative, repoRoot, new List<string> { relative }, parseOptions, LoadNet80References(dotnetRoot), full);
		}

		private static CSharpParseOptions CreateParseOptions(string projectId)
		{
			string[] symbols = projectId == "tml"
				? new[] { "CLIENT", "FNA", "NETCORE", "JETBRAINS_ANNOTATIONS" }
				: new[] { "CLIENT", "FNA", "NETCORE" };
			return new CSharpParseOptions(LanguageVersion.CSharp12, DocumentationMode.Parse, SourceCodeKind.Regular, symbols);
		}

		private static MetadataReference[] LoadNet80References(string dotnetRoot)
		{
			string directory = Path.Combine(dotnetRoot, Net80RefPack.Replace('/', Path.DirectorySeparatorChar));
			if (!Directory.Exists(directory))
				throw new InvalidOperationException("missing net8.0 reference pack: " + directory);
			string[] files = Directory.GetFiles(directory, "*.dll");
			Array.Sort(files, StringComparer.Ordinal);
			MetadataReference[] references = new MetadataReference[files.Length];
			for (int i = 0; i < files.Length; i++)
				references[i] = MetadataReference.CreateFromFile(files[i]);
			return references;
		}

		private static ProjectCompilation ParseSources(string projectId, string projectPath, string repoRoot, List<string> sources, CSharpParseOptions parseOptions, MetadataReference[] references, string absoluteOverride = null)
		{
			List<ParsedSource> parsed = new List<ParsedSource>(sources.Count);
			List<SyntaxTree> trees = new List<SyntaxTree>(sources.Count);
			foreach (string relative in sources)
			{
				string absolute = absoluteOverride ?? Path.Combine(repoRoot, relative);
				byte[] utf8 = File.ReadAllBytes(absolute);
				string text = Utf8.GetString(utf8);
				SyntaxTree tree = CSharpSyntaxTree.ParseText(SourceText.From(text, Utf8), parseOptions, path: relative);
				parsed.Add(new ParsedSource(relative, utf8, text, tree, Sha256(utf8)));
				trees.Add(tree);
			}

			CSharpCompilation compilation = CSharpCompilation.Create(
				assemblyName: projectId == "base" ? "TerrariaCensus.base" : projectId == "tml" ? "TerrariaCensus.tml" : "TerrariaCensus.fixture",
				syntaxTrees: trees,
				references: references,
				options: new CSharpCompilationOptions(
					OutputKind.DynamicallyLinkedLibrary,
					checkOverflow: false,
					allowUnsafe: false,
					concurrentBuild: false,
					deterministic: true,
					nullableContextOptions: NullableContextOptions.Disable));
			return new ProjectCompilation(projectId, projectPath, parseOptions, compilation, parsed);
		}

		private static CensusResult Analyze(ProjectCompilation project, JsonElement policy, string mode, string projectId, bool emitUnresolved)
		{
			CensusResult result = new CensusResult();
			foreach (ParsedSource source in project.Sources)
			{
				result.Sources.Add(Dict(
					("relative_path", source.RelativePath),
					("sha256", source.Sha256),
					("utf8_length", source.Utf8.Length)));
			}

			Dictionary<SyntaxTree, ParsedSource> byTree = new Dictionary<SyntaxTree, ParsedSource>();
			foreach (ParsedSource source in project.Sources)
				byTree[source.Tree] = source;

			HashSet<string> inScope = new HashSet<string>(StringComparer.Ordinal);
			List<INamedTypeSymbol> allTypes = new List<INamedTypeSymbol>();
			CollectTypes(project.Compilation.GlobalNamespace, inScope, allTypes);

			Dictionary<string, NamedConstant> constants = new Dictionary<string, NamedConstant>(StringComparer.Ordinal);
			foreach (ParsedSource source in project.Sources)
				CollectNamedConstants(source, project.Compilation.GetSemanticModel(source.Tree, true), constants, result);

			foreach (ParsedSource source in project.Sources)
			{
				SemanticModel model = project.Compilation.GetSemanticModel(source.Tree, true);
				CollectRngStreams(source, model, result);
				foreach (SyntaxNode callable in Callables(source.Tree.GetCompilationUnitRoot()))
					AnalyzeCallable(project, source, model, callable, inScope, allTypes, constants, result, emitUnresolved);
			}

			if (mode == "production")
			{
				foreach (JsonElement root in policy.GetProperty("root_methods").EnumerateArray())
				{
					if (root.GetProperty("project_id").GetString() != projectId)
						continue;
					EnsureRootCfg(project, byTree, root, result);
				}
			}

			SortRecords(result.Sources);
			SortRecords(result.Methods);
			SortRecords(result.Cfgs);
			SortRecords(result.CallSites);
			SortRecords(result.FieldAccess);
			SortRecords(result.PropertyAccess);
			SortRecords(result.NamedConstants);
			SortRecords(result.SetDefaults);
			SortRecords(result.RngStreams);
			SortRecords(result.RngSites);
			SortRecords(result.SpawnRules);
			SortRecords(result.UpdateEvents);
			SortRecords(result.Unresolved);
			if (!emitUnresolved)
				result.Unresolved.Clear();
			return result;
		}

		private static void CollectTypes(INamespaceSymbol ns, HashSet<string> inScope, List<INamedTypeSymbol> allTypes)
		{
			foreach (INamedTypeSymbol type in ns.GetTypeMembers())
				AddType(type, inScope, allTypes);
			foreach (INamespaceSymbol child in ns.GetNamespaceMembers())
				CollectTypes(child, inScope, allTypes);
		}

		private static void AddType(INamedTypeSymbol type, HashSet<string> inScope, List<INamedTypeSymbol> allTypes)
		{
			allTypes.Add(type);
			string meta = MetadataName(type);
			if (!string.IsNullOrEmpty(meta))
				inScope.Add(meta);
			inScope.Add(type.ToDisplayString(SymbolDisplayFormat.FullyQualifiedFormat).Replace("global::", string.Empty));
			inScope.Add(type.Name);
			foreach (INamedTypeSymbol nested in type.GetTypeMembers())
				AddType(nested, inScope, allTypes);
		}

		private static IEnumerable<SyntaxNode> Callables(SyntaxNode root)
		{
			foreach (SyntaxNode node in root.DescendantNodesAndSelf())
			{
				if (node is MethodDeclarationSyntax || node is ConstructorDeclarationSyntax || node is LocalFunctionStatementSyntax || node is AccessorDeclarationSyntax || node is AnonymousFunctionExpressionSyntax)
					yield return node;
			}
		}

		private static void AnalyzeCallable(
			ProjectCompilation project,
			ParsedSource source,
			SemanticModel model,
			SyntaxNode callable,
			HashSet<string> inScope,
			List<INamedTypeSymbol> allTypes,
			Dictionary<string, NamedConstant> constants,
			CensusResult result,
			bool emitUnresolved)
		{
			ByteSpan span = SpanForSyntax(callable, source);
			string name = CallableName(callable);
			string kind = CallableKind(callable);
			ISymbol declared = model.GetDeclaredSymbol(callable);
			IMethodSymbol methodSymbol = declared as IMethodSymbol;
			if (methodSymbol == null && callable is AnonymousFunctionExpressionSyntax)
			{
				IOperation opAnon = model.GetOperation(callable);
				if (opAnon is IAnonymousFunctionOperation anonFn)
					methodSymbol = anonFn.Symbol;
			}

			string documentationId = methodSymbol != null ? DocumentationCommentId.CreateDeclarationId(methodSymbol) : null;
			if (string.IsNullOrEmpty(documentationId))
				documentationId = FallbackDocId(callable, name);
			string symbolKey = SymbolKey(documentationId, source.RelativePath, span);
			result.Methods.Add(Dict(
				("name", name),
				("kind", kind),
				("body_kind", BodyKind(callable)),
				("documentation_id", documentationId),
				("symbol_key", symbolKey),
				("relative_path", source.RelativePath),
				("start", span.Start),
				("end", span.End),
				("span_sha256", span.Sha256)));

			int loopBackEdges = 0;
			int blockCount = 0;
			int conditionalBlocks = 0;
			ControlFlowGraph cfg = null;
			if (callable.Span.Length <= CfgSpanLimit)
				cfg = TryCreateCfg(callable, model);
			if (cfg != null)
			{
				blockCount = cfg.Blocks.Length;
				loopBackEdges = CountLoopBackEdges(cfg);
				foreach (BasicBlock block in cfg.Blocks)
				{
					if (block.ConditionKind != ControlFlowConditionKind.None)
						conditionalBlocks++;
				}
			}

			result.Cfgs.Add(Dict(
				("method", name),
				("documentation_id", documentationId),
				("symbol_key", symbolKey),
				("block_count", blockCount),
				("loop_back_edges", loopBackEdges),
				("conditional_blocks", conditionalBlocks),
				("relative_path", source.RelativePath),
				("start", span.Start),
				("end", span.End),
				("span_sha256", span.Sha256)));

			IMethodSymbol caller = methodSymbol;
			int ordinal = 0;
			if (cfg != null)
			{
				foreach (BasicBlock block in cfg.Blocks)
				{
					foreach (IOperation operation in block.Operations)
						WalkOperation(operation, caller, source, inScope, allTypes, constants, result, emitUnresolved, documentationId, ref ordinal);
					if (block.BranchValue != null)
						WalkOperation(block.BranchValue, caller, source, inScope, allTypes, constants, result, emitUnresolved, documentationId, ref ordinal);
				}
			}
			else if (callable.Span.Length <= CfgSpanLimit)
			{
				IOperation body = OperationForCallable(model, callable);
				if (body != null)
					WalkOperation(body, caller, source, inScope, allTypes, constants, result, emitUnresolved, documentationId, ref ordinal);
				else
					WalkSyntax(callable, model, caller, source, inScope, allTypes, constants, result, emitUnresolved, documentationId, ref ordinal);
			}
			else
			{
				WalkSyntax(callable, model, caller, source, inScope, allTypes, constants, result, emitUnresolved, documentationId, ref ordinal);
			}

			if (callable is MethodDeclarationSyntax methodDecl && DefaultsMethodNames.Contains(methodDecl.Identifier.ValueText))
				CollectSetDefaults(methodDecl, model, source, constants, result, documentationId);
			CollectSpawnReturns(callable, model, source, result);
		}

		private static void EnsureRootCfg(ProjectCompilation project, Dictionary<SyntaxTree, ParsedSource> byTree, JsonElement root, CensusResult result)
		{
			string methodName = root.GetProperty("method").GetString();
			string typeName = root.GetProperty("type").GetString();
			string sourcePath = root.GetProperty("source_path").GetString();
			List<string> expected = new List<string>();
			foreach (JsonElement item in root.GetProperty("parameter_types").EnumerateArray())
				expected.Add(item.GetString());
			ParsedSource source = null;
			foreach (ParsedSource item in project.Sources)
			{
				if (item.RelativePath == sourcePath)
				{
					source = item;
					break;
				}
			}
			if (source == null)
				return;
			foreach (MethodDeclarationSyntax method in source.Tree.GetCompilationUnitRoot().DescendantNodes().OfType<MethodDeclarationSyntax>())
			{
				if (method.Identifier.ValueText != methodName)
					continue;
				if (ContainingTypeName(method) != typeName)
					continue;
				List<string> actual = new List<string>();
				foreach (ParameterSyntax parameter in method.ParameterList.Parameters)
					actual.Add(NormalizeType(parameter.Type));
				if (!actual.SequenceEqual(expected))
					continue;
				ByteSpan span = SpanForSyntax(method, source);
				string fallback = "M:" + typeName + "." + methodName + "(" + string.Join(",", expected) + ")";
				bool exists = false;
				foreach (Dictionary<string, object> cfg in result.Cfgs)
				{
					if ((string)cfg["relative_path"] == source.RelativePath && (int)cfg["start"] == span.Start && (int)cfg["end"] == span.End)
					{
						exists = true;
						break;
					}
				}
				if (!exists)
				{
					result.Cfgs.Add(Dict(
						("method", methodName),
						("documentation_id", fallback),
						("symbol_key", SymbolKey(fallback, source.RelativePath, span)),
						("block_count", 0),
						("loop_back_edges", 0),
						("conditional_blocks", 0),
						("relative_path", source.RelativePath),
						("start", span.Start),
						("end", span.End),
						("span_sha256", span.Sha256)));
				}
				_ = byTree;
				return;
			}
		}

		private static void WalkOperation(
			IOperation operation,
			IMethodSymbol caller,
			ParsedSource source,
			HashSet<string> inScope,
			List<INamedTypeSymbol> allTypes,
			Dictionary<string, NamedConstant> constants,
			CensusResult result,
			bool emitUnresolved,
			string callerDoc,
			ref int ordinal)
		{
			foreach (IOperation node in DescendantsAndSelf(operation))
			{
				if (node.Syntax != null && IsInNestedCallable(node.Syntax, operation.Syntax))
					continue;
				if (node is IInvocationOperation invocation)
					HandleInvocation(invocation, caller, source, inScope, allTypes, result, emitUnresolved, callerDoc, ref ordinal);
				else if (node is IDynamicInvocationOperation dynamicInvocation)
					HandleDynamic(dynamicInvocation, source, result, emitUnresolved, callerDoc, ref ordinal);
				else if (node is IFieldReferenceOperation fieldRef)
					HandleField(fieldRef, source, result);
				else if (node is IParameterReferenceOperation parameterRef)
					HandleParameter(parameterRef, source, result);
				else if (node is IPropertyReferenceOperation propertyRef)
					HandleProperty(propertyRef, source, result);
				else if (node is IReturnOperation ret)
					HandleReturn(ret, source, result);
				else if (node.ConstantValue.HasValue)
					HandleConstantReturn(node, source, result);
				else if (node is IObjectCreationOperation creation)
					HandleRngConstruction(creation, source, result);
				else if (node is IAssignmentOperation assignment)
					HandleStreamAssignment(assignment, source, result);
			}
		}

		private static void WalkSyntax(
			SyntaxNode callable,
			SemanticModel model,
			IMethodSymbol caller,
			ParsedSource source,
			HashSet<string> inScope,
			List<INamedTypeSymbol> allTypes,
			Dictionary<string, NamedConstant> constants,
			CensusResult result,
			bool emitUnresolved,
			string callerDoc,
			ref int ordinal)
		{
			foreach (SyntaxNode node in OwnDescendants(callable))
			{
				if (node is InvocationExpressionSyntax invoke)
				{
					IOperation op = SafeGetOperation(model, invoke);
					if (op is IInvocationOperation invocation)
						HandleInvocation(invocation, caller, source, inScope, allTypes, result, emitUnresolved, callerDoc, ref ordinal);
					else if (op is IDynamicInvocationOperation dynamicInvocation)
						HandleDynamic(dynamicInvocation, source, result, emitUnresolved, callerDoc, ref ordinal);
					else
						HandleSyntaxInvocation(invoke, model, caller, source, inScope, allTypes, result, emitUnresolved, callerDoc, ref ordinal);
				}
				else if (node is ReturnStatementSyntax ret)
				{
					IOperation op = SafeGetOperation(model, ret);
					if (op is IReturnOperation returnOp)
						HandleReturn(returnOp, source, result);
					else
						HandleSyntaxReturn(ret, source, result);
				}
				else if (node is AssignmentExpressionSyntax assign)
				{
					IOperation op = SafeGetOperation(model, assign);
					if (op is IAssignmentOperation assignment)
						HandleStreamAssignment(assignment, source, result);
					else
						HandleSyntaxAssignment(assign, model, source, result);
				}
			}
			_ = constants;
		}

		private static void HandleSyntaxInvocation(
			InvocationExpressionSyntax invoke,
			SemanticModel model,
			IMethodSymbol caller,
			ParsedSource source,
			HashSet<string> inScope,
			List<INamedTypeSymbol> allTypes,
			CensusResult result,
			bool emitUnresolved,
			string callerDoc,
			ref int ordinal)
		{
			ByteSpan span = SpanForSyntax(invoke, source);
			SymbolInfo info = model.GetSymbolInfo(invoke);
			IMethodSymbol target = info.Symbol as IMethodSymbol ?? info.CandidateSymbols.OfType<IMethodSymbol>().FirstOrDefault();
			string classification = "resolved";
			string resolution = "overload_resolved";
			string targetDoc = null;
			string targetKey = null;
			if (target == null)
			{
				if (invoke.Expression is MemberAccessExpressionSyntax member && model.GetTypeInfo(member.Expression).Type?.TypeKind == TypeKind.Dynamic)
					classification = "unresolved_dynamic";
				else
					classification = "unresolved_open_world";
				resolution = classification;
				if (emitUnresolved)
					AddUnresolved(result, span, classification, "invocation target did not bind");
			}
			else
			{
				target = target.OriginalDefinition;
				targetDoc = DocumentationCommentId.CreateDeclarationId(target);
				targetKey = targetDoc ?? target.ToDisplayString();
				classification = ClassifyTarget(target, inScope);
				if (target.MethodKind == MethodKind.ReducedExtension)
					resolution = "extension_overload";
				if (classification == "unresolved_delegate" || classification == "unresolved_reflection" || classification == "unresolved_open_world" || classification == "closed_world_then_unresolved_open_world")
				{
					if (emitUnresolved)
						AddUnresolved(result, span, classification, "candidate_virtual_set");
				}
				else if (classification == "resolved_out_of_scope")
					resolution = "resolved_out_of_scope";
				if (IsSpawnApi(target.Name))
					AddSpawn(result, span, "spawn_call", target.Name);
				string updateName = UpdateEventName(target.Name);
				if (updateName != null)
					AddUpdate(result, span, ordinal, updateName, callerDoc ?? (caller != null ? caller.Name : ""));
				if (IsRngMethod(target))
					AddRngSite(result, invoke, model, source, target, span, ordinal);
			}

			result.CallSites.Add(Dict(
				("caller", callerDoc ?? ""),
				("target", targetDoc ?? InvokedName(invoke)),
				("target_symbol_key", targetKey ?? ""),
				("resolution", resolution),
				("classification", classification),
				("ordinal", ordinal),
				("relative_path", source.RelativePath),
				("start", span.Start),
				("end", span.End),
				("span_sha256", span.Sha256)));
			if (target != null && IsRngMethod(target) == false && RngApiNames.Contains(InvokedName(invoke)))
				AddRngSite(result, invoke, model, source, target, span, ordinal);
			else if (target == null && RngApiNames.Contains(InvokedName(invoke)))
				AddRngSite(result, invoke, model, source, null, span, ordinal);
			ordinal++;
			_ = allTypes;
		}

		private static void HandleInvocation(
			IInvocationOperation invocation,
			IMethodSymbol caller,
			ParsedSource source,
			HashSet<string> inScope,
			List<INamedTypeSymbol> allTypes,
			CensusResult result,
			bool emitUnresolved,
			string callerDoc,
			ref int ordinal)
		{
			ByteSpan span = SpanForSyntax(invocation.Syntax, source);
			IMethodSymbol target = invocation.TargetMethod;
			string classification;
			string resolution;
			string targetDoc = null;
			string targetKey = null;
			if (target == null)
			{
				classification = ClassifyUnresolvedInvocation(invocation);
				resolution = classification;
				if (emitUnresolved)
					AddUnresolved(result, span, classification, "invocation target did not bind");
			}
			else
			{
				target = target.OriginalDefinition;
				targetDoc = DocumentationCommentId.CreateDeclarationId(target);
				targetKey = targetDoc ?? target.ToDisplayString();
				classification = ClassifyTarget(target, inScope);
				resolution = target.MethodKind == MethodKind.ReducedExtension ? "extension_overload" : "overload_resolved";
				if (classification == "closed_world_then_unresolved_open_world" || classification == "unresolved_open_world")
				{
					List<string> candidates = CandidateVirtualSet(target, allTypes);
					if (emitUnresolved)
					{
						Dictionary<string, object> record = Dict(
							("classification", classification),
							("reason", "candidate_virtual_set"),
							("candidate_virtual_set", candidates),
							("unresolved_open_world", classification == "unresolved_open_world" || classification == "closed_world_then_unresolved_open_world" ? "unresolved_open_world" : ""),
							("relative_path", source.RelativePath),
							("start", span.Start),
							("end", span.End),
							("span_sha256", span.Sha256));
						result.Unresolved.Add(record);
					}
				}
				else if (classification == "unresolved_delegate" || classification == "unresolved_reflection")
				{
					if (emitUnresolved)
						AddUnresolved(result, span, classification, classification);
				}
				else if (classification == "resolved_out_of_scope")
					resolution = "resolved_out_of_scope";
				if (IsSpawnApi(target.Name))
					AddSpawn(result, span, "spawn_call", target.Name);
				string updateName = UpdateEventName(target.Name);
				if (updateName != null)
					AddUpdate(result, span, ordinal, updateName, callerDoc ?? (caller != null ? caller.Name : ""));
				if (IsRngMethod(target) && invocation.Syntax is InvocationExpressionSyntax invokeSyntax)
					AddRngSite(result, invokeSyntax, invocation.SemanticModel, source, target, span, ordinal);
			}

			result.CallSites.Add(Dict(
				("caller", callerDoc ?? ""),
				("target", targetDoc ?? (invocation.Syntax is InvocationExpressionSyntax invoke2 ? InvokedName(invoke2) : "")),
				("target_symbol_key", targetKey ?? ""),
				("resolution", resolution),
				("classification", classification),
				("ordinal", ordinal),
				("relative_path", source.RelativePath),
				("start", span.Start),
				("end", span.End),
				("span_sha256", span.Sha256)));
			ordinal++;
		}

		private static void HandleDynamic(IDynamicInvocationOperation dynamicInvocation, ParsedSource source, CensusResult result, bool emitUnresolved, string callerDoc, ref int ordinal)
		{
			ByteSpan span = SpanForSyntax(dynamicInvocation.Syntax, source);
			result.CallSites.Add(Dict(
				("caller", callerDoc ?? ""),
				("target", "dynamic"),
				("target_symbol_key", ""),
				("resolution", "unresolved_dynamic"),
				("classification", "unresolved_dynamic"),
				("ordinal", ordinal),
				("relative_path", source.RelativePath),
				("start", span.Start),
				("end", span.End),
				("span_sha256", span.Sha256)));
			if (emitUnresolved)
				AddUnresolved(result, span, "unresolved_dynamic", "IDynamicInvocationOperation");
			ordinal++;
		}

		private static void HandleField(IFieldReferenceOperation fieldRef, ParsedSource source, CensusResult result)
		{
			IFieldSymbol field = fieldRef.Field;
			string doc = DocumentationCommentId.CreateDeclarationId(field) ?? ContainingDisplay(field);
			string mode = AccessMode(fieldRef);
			bool entityArray = IsEntityArray(field);
			ByteSpan span = SpanForSyntax(fieldRef.Syntax, source);
			result.FieldAccess.Add(Dict(
				("symbol", doc),
				("mode", mode),
				("read_write", mode == "read_write" ? "read_write" : ""),
				("out_write", mode == "out_write" ? "out_write" : ""),
				("in_read", mode == "in_read" ? "in_read" : ""),
				("entity_array", entityArray),
				("relative_path", source.RelativePath),
				("start", span.Start),
				("end", span.End),
				("span_sha256", span.Sha256)));
		}

		private static void HandleParameter(IParameterReferenceOperation parameterRef, ParsedSource source, CensusResult result)
		{
			IParameterSymbol parameter = parameterRef.Parameter;
			string mode = AccessMode(parameterRef);
			if (parameter.RefKind == RefKind.None && mode == "read")
				return;
			if (parameter.RefKind == RefKind.In && mode == "read")
				mode = "in_read";
			if (parameter.RefKind == RefKind.Out && mode == "write")
				mode = "out_write";
			ByteSpan span = SpanForSyntax(parameterRef.Syntax, source);
			string symbol = "parameter:" + parameter.Name;
			result.FieldAccess.Add(Dict(
				("symbol", symbol),
				("mode", mode),
				("read_write", mode == "read_write" ? "read_write" : ""),
				("out_write", mode == "out_write" ? "out_write" : ""),
				("in_read", mode == "in_read" ? "in_read" : ""),
				("entity_array", false),
				("relative_path", source.RelativePath),
				("start", span.Start),
				("end", span.End),
				("span_sha256", span.Sha256)));
		}

		private static void HandleProperty(IPropertyReferenceOperation propertyRef, ParsedSource source, CensusResult result)
		{
			IPropertySymbol property = propertyRef.Property;
			string doc = DocumentationCommentId.CreateDeclarationId(property) ?? ContainingDisplay(property);
			string mode = AccessMode(propertyRef);
			ByteSpan span = SpanForSyntax(propertyRef.Syntax, source);
			result.PropertyAccess.Add(Dict(
				("symbol", doc),
				("mode", mode),
				("relative_path", source.RelativePath),
				("start", span.Start),
				("end", span.End),
				("span_sha256", span.Sha256)));
			if (IsRngTypeName(property.Type.Name) || StreamMemberNames.Contains(property.Name))
			{
				result.RngStreams.Add(Dict(
					("symbol", doc),
					("name", property.Name),
					("kind", "property_access"),
					("liveness", PropertyLiveness(property, propertyRef)),
					("relative_path", source.RelativePath),
					("start", span.Start),
					("end", span.End),
					("span_sha256", span.Sha256)));
			}
		}

		private static void HandleReturn(IReturnOperation ret, ParsedSource source, CensusResult result)
		{
			if (ret.ReturnedValue != null)
				HandleConstantReturn(ret.ReturnedValue, source, result);
		}

		private static void HandleConstantReturn(IOperation value, ParsedSource source, CensusResult result)
		{
			if (!IsReturnContext(value) || !value.ConstantValue.HasValue || value.ConstantValue.Value == null)
				return;
			int? number = ConvertToInt32(value.ConstantValue.Value);
			if (number == null)
				return;
			ByteSpan span = SpanForSyntax(value.Syntax, source);
			if (number.Value == 200)
				AddSpawn(result, span, "failure_sentinel", "return 200");
			else if (number.Value == -1)
				AddSpawn(result, span, "no_slot", "return -1");
			else if (number.Value == 600 || number.Value == 6000)
				AddSpawn(result, span, "failure_sentinel", "return " + number.Value.ToString(CultureInfo.InvariantCulture));
		}

		private static bool IsReturnContext(IOperation operation)
		{
			for (IOperation current = operation; current != null; current = current.Parent)
			{
				if (current is IReturnOperation)
					return true;
			}
			for (SyntaxNode node = operation.Syntax; node != null; node = node.Parent)
			{
				if (node is ReturnStatementSyntax)
					return true;
				if (node is MethodDeclarationSyntax || node is LocalFunctionStatementSyntax || node is AnonymousFunctionExpressionSyntax || node is AccessorDeclarationSyntax)
					return false;
			}
			return false;
		}

		private static int? ConvertToInt32(object value)
		{
			try
			{
				return Convert.ToInt32(value, CultureInfo.InvariantCulture);
			}
			catch (Exception)
			{
				return null;
			}
		}

		private static void CollectSpawnReturns(SyntaxNode callable, SemanticModel model, ParsedSource source, CensusResult result)
		{
			foreach (ReturnStatementSyntax ret in OwnDescendants(callable).OfType<ReturnStatementSyntax>())
			{
				ByteSpan span = SpanForSyntax(ret, source);
				if (ret.Expression != null)
				{
					Optional<object> constant = default(Optional<object>);
					try
					{
						constant = model.GetConstantValue(ret.Expression);
					}
					catch (Exception)
					{
					}
					if (constant.HasValue && constant.Value != null)
					{
						int? number = ConvertToInt32(constant.Value);
						if (number == 200)
						{
							AddSpawn(result, span, "failure_sentinel", "return 200");
							continue;
						}
						if (number == -1)
						{
							AddSpawn(result, span, "no_slot", "return -1");
							continue;
						}
					}
				}
				IfStatementSyntax ifStmt = ret.Ancestors().OfType<IfStatementSyntax>().FirstOrDefault();
				if (ifStmt == null)
					continue;
				string cond = Compact(ifStmt.Condition.ToString());
				if (cond.IndexOf("active", StringComparison.Ordinal) >= 0)
					AddSpawn(result, span, "inactive_slot", cond);
				else if (cond.IndexOf("replaceable", StringComparison.Ordinal) >= 0)
					AddSpawn(result, span, "replaceable_slot", cond);
				else if (cond.IndexOf("200", StringComparison.Ordinal) >= 0)
					AddSpawn(result, span, "failure_check", cond);
			}
		}

		private static void HandleSyntaxReturn(ReturnStatementSyntax ret, ParsedSource source, CensusResult result)
		{
			if (ret.Expression == null)
				return;
			string text = Compact(ret.ToString());
			ByteSpan span = SpanForSyntax(ret, source);
			if (text.IndexOf("return 200", StringComparison.Ordinal) >= 0)
				AddSpawn(result, span, "failure_sentinel", "return 200");
			else if (text.IndexOf("return -1", StringComparison.Ordinal) >= 0)
				AddSpawn(result, span, "no_slot", "return -1");
		}

		private static void HandleRngConstruction(IObjectCreationOperation creation, ParsedSource source, CensusResult result)
		{
			if (creation.Type == null || !IsRngTypeName(creation.Type.Name))
				return;
			ByteSpan span = SpanForSyntax(creation.Syntax, source);
			string doc = DocumentationCommentId.CreateDeclarationId(creation.Type) ?? creation.Type.Name;
			result.RngStreams.Add(Dict(
				("symbol", doc),
				("name", creation.Type.Name),
				("kind", "construction"),
				("liveness", "constructed"),
				("relative_path", source.RelativePath),
				("start", span.Start),
				("end", span.End),
				("span_sha256", span.Sha256)));
		}

		private static void HandleStreamAssignment(IAssignmentOperation assignment, ParsedSource source, CensusResult result)
		{
			string left = Compact(assignment.Target.Syntax.ToString());
			if (!LooksLikeStreamTarget(left) && !IsRngOperation(assignment.Target))
				return;
			ByteSpan span = SpanForSyntax(assignment.Syntax, source);
			string symbol = StreamSymbol(assignment.Target);
			result.RngStreams.Add(Dict(
				("symbol", symbol),
				("name", left),
				("kind", "assignment"),
				("liveness", "reassigned"),
				("relative_path", source.RelativePath),
				("start", span.Start),
				("end", span.End),
				("span_sha256", span.Sha256)));
		}

		private static void HandleSyntaxAssignment(AssignmentExpressionSyntax assign, SemanticModel model, ParsedSource source, CensusResult result)
		{
			string left = Compact(assign.Left.ToString());
			if (!LooksLikeStreamTarget(left))
				return;
			ByteSpan span = SpanForSyntax(assign, source);
			SymbolInfo info = model.GetSymbolInfo(assign.Left);
			string symbol = info.Symbol != null ? (DocumentationCommentId.CreateDeclarationId(info.Symbol) ?? left) : left;
			result.RngStreams.Add(Dict(
				("symbol", symbol),
				("name", left),
				("kind", "assignment"),
				("liveness", "reassigned"),
				("relative_path", source.RelativePath),
				("start", span.Start),
				("end", span.End),
				("span_sha256", span.Sha256)));
		}

		private static void AddRngSite(CensusResult result, InvocationExpressionSyntax invoke, SemanticModel model, ParsedSource source, IMethodSymbol target, ByteSpan span, int ordinal)
		{
			string api = target != null ? (DocumentationCommentId.CreateDeclarationId(target) ?? target.Name) : InvokedName(invoke);
			string receiver = ReceiverText(invoke);
			string guard = CfgGuard(invoke);
			string args = ArgumentOps(invoke, model);
			int arity = invoke.ArgumentList != null ? invoke.ArgumentList.Arguments.Count : 0;
			result.RngSites.Add(Dict(
				("receiver", receiver),
				("api_symbol", api),
				("api_name", InvokedName(invoke)),
				("arity", arity),
				("argument_operations", args),
				("cfg_guard", guard),
				("evaluation_ordinal", ordinal),
				("relative_path", source.RelativePath),
				("start", span.Start),
				("end", span.End),
				("span_sha256", span.Sha256)));
		}

		private static void CollectRngStreams(ParsedSource source, SemanticModel model, CensusResult result)
		{
			foreach (FieldDeclarationSyntax field in source.Tree.GetCompilationUnitRoot().DescendantNodes().OfType<FieldDeclarationSyntax>())
			{
				string typeName = Compact(field.Declaration.Type.ToString());
				bool threadStatic = HasAttribute(field.AttributeLists, "ThreadStatic");
				foreach (VariableDeclaratorSyntax variable in field.Declaration.Variables)
				{
					string name = variable.Identifier.ValueText;
					if (!IsRngTypeName(SimpleName(typeName)) && !StreamMemberNames.Contains(name))
						continue;
					if (!IsRngTypeName(SimpleName(typeName)) && !threadStatic && name != "liveSeed" && name != "seed")
						continue;
					ISymbol symbol = model.GetDeclaredSymbol(variable);
					string doc = symbol != null ? (DocumentationCommentId.CreateDeclarationId(symbol) ?? ContainingTypeName(field) + "." + name) : ContainingTypeName(field) + "." + name;
					string liveness = threadStatic ? "thread_static" : (IsRngTypeName(SimpleName(typeName)) ? "field" : "seed_state");
					ByteSpan span = SpanForSyntax(variable, source);
					result.RngStreams.Add(Dict(
						("symbol", doc),
						("name", name),
						("kind", "field"),
						("liveness", liveness),
						("relative_path", source.RelativePath),
						("start", span.Start),
						("end", span.End),
						("span_sha256", span.Sha256)));
				}
			}

			foreach (PropertyDeclarationSyntax prop in source.Tree.GetCompilationUnitRoot().DescendantNodes().OfType<PropertyDeclarationSyntax>())
			{
				string typeName = Compact(prop.Type.ToString());
				string name = prop.Identifier.ValueText;
				if (!IsRngTypeName(SimpleName(typeName)) && !StreamMemberNames.Contains(name))
					continue;
				if (!IsRngTypeName(SimpleName(typeName)))
					continue;
				ISymbol symbol = model.GetDeclaredSymbol(prop);
				string doc = symbol != null ? (DocumentationCommentId.CreateDeclarationId(symbol) ?? ContainingTypeName(prop) + "." + name) : ContainingTypeName(prop) + "." + name;
				string liveness = PropertyLivenessSyntax(prop);
				ByteSpan span = SpanForSyntax(prop, source);
				result.RngStreams.Add(Dict(
					("symbol", doc),
					("name", name),
					("kind", "property"),
					("liveness", liveness),
					("relative_path", source.RelativePath),
					("start", span.Start),
					("end", span.End),
					("span_sha256", span.Sha256)));
			}
		}

		private static void CollectNamedConstants(ParsedSource source, SemanticModel model, Dictionary<string, NamedConstant> constants, CensusResult result)
		{
			foreach (TypeDeclarationSyntax typeDecl in source.Tree.GetCompilationUnitRoot().DescendantNodes().OfType<TypeDeclarationSyntax>())
			{
				string typeName = QualifiedTypeName(typeDecl);
				bool npcid = typeName.EndsWith(".NPCID", StringComparison.Ordinal) || typeName == "NPCID" || typeName.EndsWith(".NPCAIStyleID", StringComparison.Ordinal);
				foreach (FieldDeclarationSyntax field in typeDecl.Members.OfType<FieldDeclarationSyntax>())
				{
					if (field.Parent != typeDecl)
						continue;
					bool isConst = field.Modifiers.Any(SyntaxKind.ConstKeyword);
					bool isReadonly = field.Modifiers.Any(SyntaxKind.ReadOnlyKeyword);
					if (!isConst && !isReadonly)
						continue;
					if (!npcid && typeName != "ScannerFixtures.NPCID" && typeName != "NPCID")
						continue;
					foreach (VariableDeclaratorSyntax variable in field.Declaration.Variables)
					{
						string name = variable.Identifier.ValueText;
						if (name == "Factory")
							continue;
						long? value = ConstantValue(variable.Initializer?.Value, model);
						string qualified = typeName + "." + name;
						string simple = TypeSimple(typeName) + "." + name;
						ISymbol symbol = model.GetDeclaredSymbol(variable);
						string doc = symbol != null ? (DocumentationCommentId.CreateDeclarationId(symbol) ?? "F:" + qualified) : "F:" + qualified;
						NamedConstant constant = new NamedConstant
						{
							Qualified = qualified,
							Name = name,
							DocId = doc,
							Value = value
						};
						constants[qualified] = constant;
						constants[simple] = constant;
						constants[name] = constant;
						ByteSpan span = SpanForSyntax(variable, source);
						result.NamedConstants.Add(Dict(
							("name", simple),
							("qualified", qualified),
							("documentation_id", doc),
							("value", value.HasValue ? (object)value.Value : ""),
							("relative_path", source.RelativePath),
							("start", span.Start),
							("end", span.End),
							("span_sha256", span.Sha256)));
					}
				}
			}
		}

		private static void CollectSetDefaults(MethodDeclarationSyntax method, SemanticModel model, ParsedSource source, Dictionary<string, NamedConstant> constants, CensusResult result, string documentationId)
		{
			if (method.Body == null)
				return;
			foreach (IfStatementSyntax ifStmt in OwnDescendants(method).OfType<IfStatementSyntax>())
			{
				ExpressionSyntax condition = ifStmt.Condition;
				List<long> ids = new List<long>();
				List<string> names = new List<string>();
				CollectTypeTokens(condition, model, constants, ids, names);
				bool residual = ids.Count == 0 || ContainsResidual(condition);
				ByteSpan span = SpanForSyntax(condition, source);
				string residualText = residual ? Compact(condition.ToString()) : "";
				result.SetDefaults.Add(Dict(
					("kind", residual && ids.Count == 0 ? "residual_condition" : "condition"),
					("method", documentationId),
					("type_ids", ids),
					("named_constants", names),
					("residual_condition", residualText),
					("condition", Compact(condition.ToString())),
					("relative_path", source.RelativePath),
					("start", span.Start),
					("end", span.End),
					("span_sha256", span.Sha256)));
			}

			foreach (SwitchStatementSyntax sw in OwnDescendants(method).OfType<SwitchStatementSyntax>())
			{
				ByteSpan switchSpan = SpanForSyntax(sw.Expression, source);
				result.SetDefaults.Add(Dict(
					("kind", "switch"),
					("method", documentationId),
					("type_ids", new List<long>()),
					("named_constants", new List<string>()),
					("residual_condition", ""),
					("condition", Compact(sw.Expression.ToString())),
					("relative_path", source.RelativePath),
					("start", switchSpan.Start),
					("end", switchSpan.End),
					("span_sha256", switchSpan.Sha256)));
				int sectionOrdinal = 0;
				foreach (SwitchSectionSyntax section in sw.Sections)
				{
					foreach (SwitchLabelSyntax label in section.Labels)
					{
						List<long> ids = new List<long>();
						List<string> names = new List<string>();
						if (label is CaseSwitchLabelSyntax caseLabel)
							CollectTypeTokens(caseLabel.Value, model, constants, ids, names);
						ByteSpan span = SpanForSyntax(label, source);
						result.SetDefaults.Add(Dict(
							("kind", "switch_section"),
							("method", documentationId),
							("type_ids", ids),
							("named_constants", names),
							("residual_condition", ""),
							("condition", Compact(label.ToString())),
							("section", sectionOrdinal),
							("relative_path", source.RelativePath),
							("start", span.Start),
							("end", span.End),
							("span_sha256", span.Sha256)));
					}
					sectionOrdinal++;
				}
			}

			foreach (AssignmentExpressionSyntax assign in OwnDescendants(method).OfType<AssignmentExpressionSyntax>())
			{
				if (!assign.IsKind(SyntaxKind.SimpleAssignmentExpression))
					continue;
				string field = AssignedFieldName(assign.Left);
				if (field == null || !TrackedFields.Contains(field))
					continue;
				List<long> ids = new List<long>();
				List<string> names = new List<string>();
				CollectTypeTokens(assign.Right, model, constants, ids, names);
				ByteSpan span = SpanForSyntax(assign, source);
				result.SetDefaults.Add(Dict(
					("kind", "assignment_" + field),
					("method", documentationId),
					("type_ids", ids),
					("named_constants", names),
					("residual_condition", ""),
					("condition", Compact(assign.ToString())),
					("field", field),
					("relative_path", source.RelativePath),
					("start", span.Start),
					("end", span.End),
					("span_sha256", span.Sha256)));
			}
		}

		private static void CollectTypeTokens(ExpressionSyntax expression, SemanticModel model, Dictionary<string, NamedConstant> constants, List<long> ids, List<string> names)
		{
			if (expression == null)
				return;
			switch (expression)
			{
				case ParenthesizedExpressionSyntax paren:
					CollectTypeTokens(paren.Expression, model, constants, ids, names);
					return;
				case PrefixUnaryExpressionSyntax unary:
					CollectTypeTokens(unary.Operand, model, constants, ids, names);
					return;
				case BinaryExpressionSyntax binary:
					CollectTypeTokens(binary.Left, model, constants, ids, names);
					CollectTypeTokens(binary.Right, model, constants, ids, names);
					return;
				case MemberAccessExpressionSyntax member:
				{
					string qualified = Compact(member.ToString());
					NamedConstant constant;
					if (constants.TryGetValue(qualified, out constant) || (SimpleName(member.Expression.ToString()) == "NPCID" && constants.TryGetValue(member.Name.Identifier.ValueText, out constant)))
					{
						if (constant.Value.HasValue && !ids.Contains(constant.Value.Value))
							ids.Add(constant.Value.Value);
						string named = TypeSimple(constant.Qualified.Contains('.') ? constant.Qualified : "NPCID." + constant.Name);
						if (constant.Qualified.IndexOf("NPCID", StringComparison.Ordinal) >= 0)
							named = "NPCID." + constant.Name;
						if (!names.Contains(constant.Qualified))
							names.Add(constant.Qualified);
						if (!names.Contains(named))
							names.Add(named);
					}
					return;
				}
				case LiteralExpressionSyntax literal:
				{
					long? value = ConstantValue(literal, model);
					if (value.HasValue && !ids.Contains(value.Value))
						ids.Add(value.Value);
					return;
				}
				case ConditionalExpressionSyntax conditional:
					CollectTypeTokens(conditional.Condition, model, constants, ids, names);
					CollectTypeTokens(conditional.WhenTrue, model, constants, ids, names);
					CollectTypeTokens(conditional.WhenFalse, model, constants, ids, names);
					return;
				case IdentifierNameSyntax ident:
				{
					NamedConstant named;
					if (constants.TryGetValue(ident.Identifier.ValueText, out named))
					{
						if (named.Value.HasValue && !ids.Contains(named.Value.Value))
							ids.Add(named.Value.Value);
						if (!names.Contains(named.Qualified))
							names.Add(named.Qualified);
					}
					return;
				}
			}
			foreach (ExpressionSyntax child in expression.ChildNodes().OfType<ExpressionSyntax>())
				CollectTypeTokens(child, model, constants, ids, names);
		}

		private static bool ContainsResidual(ExpressionSyntax expression)
		{
			foreach (IdentifierNameSyntax ident in expression.DescendantNodesAndSelf().OfType<IdentifierNameSyntax>())
			{
				string name = ident.Identifier.ValueText;
				if (name == "Remix" || name == "zenithWorld" || name == "getGoodWorld" || name == "tenthAnniversaryWorld" || name == "remixWorld" || name == "dedServ" || name == "gameModeData" || name == "sizeScaleOverride" || name == "Count" || name == "flag")
					return true;
			}
			foreach (MemberAccessExpressionSyntax member in expression.DescendantNodesAndSelf().OfType<MemberAccessExpressionSyntax>())
			{
				string text = Compact(member.ToString());
				if (text.StartsWith("Main.", StringComparison.Ordinal) || text.StartsWith("DefaultsWorld.", StringComparison.Ordinal) || text.StartsWith("NPCID.Sets.", StringComparison.Ordinal) || text.StartsWith("spawnparams.", StringComparison.Ordinal))
					return true;
			}
			if (expression is BinaryExpressionSyntax binary && (binary.IsKind(SyntaxKind.GreaterThanOrEqualExpression) || binary.IsKind(SyntaxKind.LessThanOrEqualExpression) || binary.IsKind(SyntaxKind.LessThanExpression) || binary.IsKind(SyntaxKind.GreaterThanExpression)))
				return true;
			if (expression is PrefixUnaryExpressionSyntax unary && unary.IsKind(SyntaxKind.LogicalNotExpression))
				return true;
			return false;
		}

		private static string ClassifyTarget(IMethodSymbol target, HashSet<string> inScope)
		{
			if (IsReflectionInvoke(target))
				return "unresolved_reflection";
			if (target.MethodKind == MethodKind.DelegateInvoke)
				return "unresolved_delegate";
			INamedTypeSymbol containing = target.ContainingType;
			if (containing != null)
			{
				string meta = MetadataName(containing);
				if (!inScope.Contains(meta) && !inScope.Contains(containing.Name))
				{
					if (containing.SpecialType != SpecialType.None)
						return "resolved_out_of_scope";
					string ns = containing.ContainingNamespace != null ? containing.ContainingNamespace.ToDisplayString() : "";
					if (ns.StartsWith("System", StringComparison.Ordinal) || ns.StartsWith("Microsoft", StringComparison.Ordinal))
						return "resolved_out_of_scope";
					return "resolved_out_of_scope";
				}
			}
			if (containing != null && containing.TypeKind == TypeKind.Interface)
				return "unresolved_open_world";
			if ((target.IsVirtual || target.IsAbstract || target.IsOverride) && containing != null && !containing.IsSealed)
				return "closed_world_then_unresolved_open_world";
			return "resolved";
		}

		private static string ClassifyUnresolvedInvocation(IInvocationOperation invocation)
		{
			if (invocation.Syntax is InvocationExpressionSyntax invoke)
			{
				if (invoke.Expression is MemberAccessExpressionSyntax member && member.Name.Identifier.ValueText == "Invoke")
					return "unresolved_reflection";
			}
			return "unresolved_open_world";
		}

		private static List<string> CandidateVirtualSet(IMethodSymbol target, List<INamedTypeSymbol> allTypes)
		{
			List<string> candidates = new List<string>();
			INamedTypeSymbol root = target.OriginalDefinition.ContainingType;
			if (target.IsOverride && target.OverriddenMethod != null)
				root = target.OverriddenMethod.OriginalDefinition.ContainingType;
			foreach (INamedTypeSymbol type in allTypes)
			{
				if (!InheritsOrEquals(type, root))
					continue;
				foreach (ISymbol member in type.GetMembers(target.Name))
				{
					IMethodSymbol method = member as IMethodSymbol;
					if (method == null || method.Parameters.Length != target.Parameters.Length)
						continue;
					string id = DocumentationCommentId.CreateDeclarationId(method) ?? method.ToDisplayString();
					if (!candidates.Contains(id))
						candidates.Add(id);
				}
			}
			candidates.Sort(StringComparer.Ordinal);
			return candidates;
		}

		private static bool InheritsOrEquals(INamedTypeSymbol type, INamedTypeSymbol root)
		{
			if (root == null)
				return false;
			for (INamedTypeSymbol current = type; current != null; current = current.BaseType)
			{
				if (SymbolEqualityComparer.Default.Equals(current.OriginalDefinition, root.OriginalDefinition))
					return true;
			}
			foreach (INamedTypeSymbol iface in type.AllInterfaces)
			{
				if (SymbolEqualityComparer.Default.Equals(iface.OriginalDefinition, root.OriginalDefinition))
					return true;
			}
			return false;
		}

		private static bool IsReflectionInvoke(IMethodSymbol target)
		{
			string containing = target.ContainingType != null ? target.ContainingType.ToDisplayString() : "";
			return (containing == "System.Reflection.MethodBase" || containing == "System.Reflection.MethodInfo") && target.Name == "Invoke";
		}

		private static bool IsSpawnApi(string name)
		{
			return name == "SpawnNPC" || name == "NewNPC" || name == "GetAvailableNPCSlot" || name == "NewProjectile" || name == "NewItem" || name == "NewDust" || name == "NewGore";
		}

		private static string UpdateEventName(string name)
		{
			switch (name)
			{
				case "DoUpdateInWorld":
				case "SpawnNPC":
				case "UpdateNPC":
				case "AI":
				case "VanillaAI":
				case "NPCAI":
				case "UpdateCollision":
				case "FindFrame":
				case "CheckActive":
				case "checkDead":
				case "NPCLoot":
				case "TargetClosest":
				case "PreUpdateNPCs":
				case "PostUpdateNPCs":
				case "Collision":
					return name;
				default:
					return null;
			}
		}

		private static bool IsRngMethod(IMethodSymbol method)
		{
			if (method == null)
				return false;
			if (!RngApiNames.Contains(method.Name) && method.Name != "SetSeed")
				return false;
			if (method.ContainingType != null && IsRngTypeName(method.ContainingType.Name))
				return true;
			if (method.IsExtensionMethod && method.Parameters.Length > 0 && IsRngTypeName(method.Parameters[0].Type.Name))
				return true;
			if (method.ReducedFrom != null && method.ReducedFrom.Parameters.Length > 0 && IsRngTypeName(method.ReducedFrom.Parameters[0].Type.Name))
				return true;
			return method.Name.StartsWith("Random", StringComparison.Ordinal) || method.Name == "SelectRandom" || method.Name == "NextPair" || method.Name == "NextFloat";
		}

		private static bool IsRngTypeName(string typeName)
		{
			return RngTypeNames.Contains(SimpleName(typeName ?? ""));
		}

		private static bool IsRngOperation(IOperation operation)
		{
			if (operation is IFieldReferenceOperation fieldRef)
				return IsRngTypeName(fieldRef.Field.Type.Name) || StreamMemberNames.Contains(fieldRef.Field.Name);
			if (operation is IPropertyReferenceOperation propertyRef)
				return IsRngTypeName(propertyRef.Property.Type.Name) || StreamMemberNames.Contains(propertyRef.Property.Name);
			if (operation is ILocalReferenceOperation localRef)
				return IsRngTypeName(localRef.Local.Type.Name);
			return false;
		}

		private static string StreamSymbol(IOperation operation)
		{
			if (operation is IFieldReferenceOperation fieldRef)
				return DocumentationCommentId.CreateDeclarationId(fieldRef.Field) ?? fieldRef.Field.Name;
			if (operation is IPropertyReferenceOperation propertyRef)
				return DocumentationCommentId.CreateDeclarationId(propertyRef.Property) ?? propertyRef.Property.Name;
			if (operation is ILocalReferenceOperation localRef)
				return "local:" + localRef.Local.Name;
			return Compact(operation.Syntax.ToString());
		}

		private static string AccessMode(IOperation target)
		{
			IOperation parent = target.Parent;
			while (parent is IConversionOperation || parent is IParenthesizedOperation)
				parent = parent.Parent;
			if (parent is ICompoundAssignmentOperation)
				return "read_write";
			if (parent is IIncrementOrDecrementOperation)
				return "read_write";
			if (parent is ISimpleAssignmentOperation assignment && assignment.Target == target)
			{
				IParameterReferenceOperation parameter = target as IParameterReferenceOperation;
				if (parameter != null && parameter.Parameter.RefKind == RefKind.Out)
					return "out_write";
				return "write";
			}
			if (parent is IAssignmentOperation general && general.Target == target)
				return "write";
			if (parent is IArgumentOperation argument && argument.Parameter != null)
			{
				RefKind refKind = argument.Parameter.RefKind;
				if (refKind == RefKind.Out)
					return "out_write";
				if (refKind == RefKind.In)
					return "in_read";
				if (refKind == RefKind.Ref)
					return "read_write";
			}
			IParameterReferenceOperation pref = target as IParameterReferenceOperation;
			if (pref != null)
			{
				if (pref.Parameter.RefKind == RefKind.In)
					return "in_read";
				if (pref.Parameter.RefKind == RefKind.Out)
					return "out_write";
			}
			return "read";
		}

		private static bool IsEntityArray(IFieldSymbol field)
		{
			IArrayTypeSymbol array = field.Type as IArrayTypeSymbol;
			if (array == null || array.Rank != 1)
				return false;
			string name = array.ElementType.Name;
			return name == "NPC" || name == "Item" || name == "Projectile" || name == "Dust" || name == "Gore" || name == "Player" || name == "RuntimeNpc";
		}

		private static ControlFlowGraph TryCreateCfg(SyntaxNode syntax, SemanticModel model)
		{
			try
			{
				MethodDeclarationSyntax method = syntax as MethodDeclarationSyntax;
				if (method != null)
					return ControlFlowGraph.Create(method, model);
				ConstructorDeclarationSyntax ctor = syntax as ConstructorDeclarationSyntax;
				if (ctor != null)
					return ControlFlowGraph.Create(ctor, model);
				AccessorDeclarationSyntax accessor = syntax as AccessorDeclarationSyntax;
				if (accessor != null)
					return ControlFlowGraph.Create(accessor, model);
				LocalFunctionStatementSyntax local = syntax as LocalFunctionStatementSyntax;
				if (local != null)
					return ControlFlowGraph.Create(local, model);
				IOperation operation = model.GetOperation(syntax);
				IMethodBodyOperation methodBody = operation as IMethodBodyOperation;
				if (methodBody != null)
					return ControlFlowGraph.Create(methodBody);
				IBlockOperation block = operation as IBlockOperation;
				if (block != null)
					return ControlFlowGraph.Create(block);
				IAnonymousFunctionOperation anonymous = operation as IAnonymousFunctionOperation;
				if (anonymous != null)
				{
					IBlockOperation body = anonymous.Body as IBlockOperation;
					if (body != null)
						return ControlFlowGraph.Create(body);
				}
			}
			catch (ArgumentException)
			{
			}
			catch (InvalidOperationException)
			{
			}
			return null;
		}

		private static IOperation OperationForCallable(SemanticModel model, SyntaxNode syntax)
		{
			IOperation operation = SafeGetOperation(model, syntax);
			if (operation != null)
				return operation;
			MethodDeclarationSyntax method = syntax as MethodDeclarationSyntax;
			if (method != null)
			{
				if (method.Body != null)
					return SafeGetOperation(model, method.Body);
				if (method.ExpressionBody != null)
					return SafeGetOperation(model, method.ExpressionBody);
			}
			LocalFunctionStatementSyntax local = syntax as LocalFunctionStatementSyntax;
			if (local != null)
			{
				if (local.Body != null)
					return SafeGetOperation(model, local.Body);
				if (local.ExpressionBody != null)
					return SafeGetOperation(model, local.ExpressionBody);
			}
			AccessorDeclarationSyntax accessor = syntax as AccessorDeclarationSyntax;
			if (accessor != null)
			{
				if (accessor.Body != null)
					return SafeGetOperation(model, accessor.Body);
				if (accessor.ExpressionBody != null)
					return SafeGetOperation(model, accessor.ExpressionBody);
			}
			return null;
		}

		private static IOperation SafeGetOperation(SemanticModel model, SyntaxNode syntax)
		{
			try
			{
				return model.GetOperation(syntax);
			}
			catch (Exception)
			{
				return null;
			}
		}

		private static int CountLoopBackEdges(ControlFlowGraph cfg)
		{
			int count = 0;
			foreach (BasicBlock block in cfg.Blocks)
			{
				if (IsBackEdge(block, block.FallThroughSuccessor))
					count++;
				if (IsBackEdge(block, block.ConditionalSuccessor))
					count++;
			}
			return count;
		}

		private static bool IsBackEdge(BasicBlock block, ControlFlowBranch branch)
		{
			return branch != null && branch.Destination != null && branch.Destination.Ordinal <= block.Ordinal;
		}

		private static IEnumerable<IOperation> DescendantsAndSelf(IOperation root)
		{
			Stack<IOperation> stack = new Stack<IOperation>();
			stack.Push(root);
			while (stack.Count > 0)
			{
				IOperation current = stack.Pop();
				yield return current;
				List<IOperation> children = new List<IOperation>();
				foreach (IOperation child in current.ChildOperations)
					children.Add(child);
				for (int i = children.Count - 1; i >= 0; i--)
					stack.Push(children[i]);
			}
		}

		private static IEnumerable<SyntaxNode> OwnDescendants(SyntaxNode owner)
		{
			return owner.DescendantNodes(node => node == owner || !IsCallableBoundary(node));
		}

		private static bool IsCallableBoundary(SyntaxNode node)
		{
			return node is LocalFunctionStatementSyntax || node is AnonymousFunctionExpressionSyntax;
		}

		private static bool IsInNestedCallable(SyntaxNode opSyntax, SyntaxNode owner)
		{
			for (SyntaxNode current = opSyntax; current != null && current != owner; current = current.Parent)
			{
				if (current is LocalFunctionStatementSyntax || current is AnonymousFunctionExpressionSyntax)
					return current != owner;
			}
			return false;
		}

		private static string CallableName(SyntaxNode node)
		{
			MethodDeclarationSyntax method = node as MethodDeclarationSyntax;
			if (method != null)
				return method.Identifier.ValueText;
			ConstructorDeclarationSyntax ctor = node as ConstructorDeclarationSyntax;
			if (ctor != null)
				return ctor.Identifier.ValueText;
			LocalFunctionStatementSyntax local = node as LocalFunctionStatementSyntax;
			if (local != null)
				return local.Identifier.ValueText;
			AccessorDeclarationSyntax accessor = node as AccessorDeclarationSyntax;
			if (accessor != null)
			{
				PropertyDeclarationSyntax prop = accessor.Parent != null ? accessor.Parent.Parent as PropertyDeclarationSyntax : null;
				if (prop != null)
					return prop.Identifier.ValueText;
				return accessor.Keyword.ValueText;
			}
			if (node is AnonymousFunctionExpressionSyntax)
				return "anonymous";
			return node.Kind().ToString();
		}

		private static string CallableKind(SyntaxNode node)
		{
			if (node is AnonymousFunctionExpressionSyntax)
				return "anonymous";
			if (node is LocalFunctionStatementSyntax)
				return "local";
			if (node is AccessorDeclarationSyntax)
				return "accessor";
			if (node is ConstructorDeclarationSyntax)
				return "constructor";
			return "method";
		}

		private static string BodyKind(SyntaxNode node)
		{
			MethodDeclarationSyntax method = node as MethodDeclarationSyntax;
			if (method != null)
			{
				if (method.ExpressionBody != null)
					return "expression_body";
				if (method.Body != null)
					return "block";
			}
			LocalFunctionStatementSyntax local = node as LocalFunctionStatementSyntax;
			if (local != null)
			{
				if (local.ExpressionBody != null)
					return "expression_body";
				if (local.Body != null)
					return "block";
			}
			AccessorDeclarationSyntax accessor = node as AccessorDeclarationSyntax;
			if (accessor != null)
			{
				if (accessor.ExpressionBody != null)
					return "expression_body";
				if (accessor.Body != null)
					return "block";
			}
			if (node is AnonymousFunctionExpressionSyntax)
				return "anonymous";
			return "none";
		}

		private static string FallbackDocId(SyntaxNode node, string name)
		{
			string type = ContainingTypeName(node);
			if (node is AnonymousFunctionExpressionSyntax)
				return "anonymous";
			if (string.IsNullOrEmpty(type))
				return name;
			return type + "." + name;
		}

		private static string SymbolKey(string documentationId, string relativePath, ByteSpan span)
		{
			return documentationId + "|" + relativePath + "|" + span.Start.ToString(CultureInfo.InvariantCulture) + "|" + span.End.ToString(CultureInfo.InvariantCulture);
		}

		private static string MetadataName(ITypeSymbol type)
		{
			IArrayTypeSymbol array = type as IArrayTypeSymbol;
			if (array != null)
				return MetadataName(array.ElementType) + "[]";
			IPointerTypeSymbol pointer = type as IPointerTypeSymbol;
			if (pointer != null)
				return MetadataName(pointer.PointedAtType) + "*";
			return type.ToDisplayString(SymbolDisplayFormat.FullyQualifiedFormat).Replace("global::", string.Empty);
		}

		private static string NormalizeType(TypeSyntax syntax)
		{
			if (syntax == null)
				throw new InvalidOperationException("parameter type syntax is missing");
			string raw = syntax.ToString().Replace(" ", "", StringComparison.Ordinal).TrimEnd('?');
			raw = raw.Replace("global::", "", StringComparison.Ordinal);
			string mapped;
			if (TypeAliases.TryGetValue(raw, out mapped))
				return mapped;
			return raw;
		}

		private static string ContainingTypeName(SyntaxNode node)
		{
			Stack<string> names = new Stack<string>();
			for (SyntaxNode current = node; current != null; current = current.Parent)
			{
				BaseTypeDeclarationSyntax type = current as BaseTypeDeclarationSyntax;
				if (type != null)
					names.Push(type.Identifier.ValueText);
				else
				{
					BaseNamespaceDeclarationSyntax ns = current as BaseNamespaceDeclarationSyntax;
					if (ns != null)
					{
						names.Push(ns.Name.ToString());
						break;
					}
				}
			}
			return string.Join(".", names);
		}

		private static string QualifiedTypeName(TypeDeclarationSyntax type)
		{
			return ContainingTypeName(type);
		}

		private static string TypeSimple(string qualified)
		{
			int index = qualified.LastIndexOf('.');
			if (index < 0)
				return qualified;
			int previous = qualified.LastIndexOf('.', index - 1);
			if (previous < 0)
				return qualified;
			return qualified.Substring(previous + 1);
		}

		private static string SimpleName(string typeName)
		{
			string simple = typeName ?? "";
			int dot = simple.LastIndexOf('.');
			if (dot >= 0)
				simple = simple.Substring(dot + 1);
			return simple.TrimEnd('?', '[', ']');
		}

		private static string ContainingDisplay(ISymbol symbol)
		{
			if (symbol.ContainingType != null)
				return symbol.ContainingType.Name + "." + symbol.Name;
			return symbol.Name;
		}

		private static string AssignedFieldName(ExpressionSyntax left)
		{
			IdentifierNameSyntax ident = left as IdentifierNameSyntax;
			if (ident != null)
				return ident.Identifier.ValueText;
			MemberAccessExpressionSyntax member = left as MemberAccessExpressionSyntax;
			if (member != null)
				return member.Name.Identifier.ValueText;
			return null;
		}

		private static string InvokedName(InvocationExpressionSyntax invoke)
		{
			MemberAccessExpressionSyntax member = invoke.Expression as MemberAccessExpressionSyntax;
			if (member != null)
				return member.Name.Identifier.ValueText;
			IdentifierNameSyntax ident = invoke.Expression as IdentifierNameSyntax;
			if (ident != null)
				return ident.Identifier.ValueText;
			GenericNameSyntax generic = invoke.Expression as GenericNameSyntax;
			if (generic != null)
				return generic.Identifier.ValueText;
			return Compact(invoke.Expression.ToString());
		}

		private static string ReceiverText(InvocationExpressionSyntax invoke)
		{
			MemberAccessExpressionSyntax member = invoke.Expression as MemberAccessExpressionSyntax;
			if (member != null)
				return Compact(member.Expression.ToString());
			return "implicit_this";
		}

		private static string CfgGuard(SyntaxNode node)
		{
			List<string> parts = new List<string>();
			foreach (SyntaxNode current in node.Ancestors())
			{
				BinaryExpressionSyntax binary = current as BinaryExpressionSyntax;
				if (binary != null && binary.IsKind(SyntaxKind.LogicalAndExpression))
				{
					parts.Add("ConditionalAnd");
					continue;
				}
				if (binary != null && binary.IsKind(SyntaxKind.LogicalOrExpression))
				{
					parts.Add("ConditionalOr");
					continue;
				}
				ConditionalExpressionSyntax conditional = current as ConditionalExpressionSyntax;
				if (conditional != null)
				{
					parts.Add("ConditionalExpression");
					continue;
				}
				if (current is IfStatementSyntax)
				{
					parts.Add("IfStatement");
					continue;
				}
				if (current is MethodDeclarationSyntax || current is ConstructorDeclarationSyntax || current is AccessorDeclarationSyntax || current is LocalFunctionStatementSyntax)
					break;
			}
			return parts.Count == 0 ? "none" : string.Join("/", parts);
		}

		private static string ArgumentOps(InvocationExpressionSyntax invoke, SemanticModel model)
		{
			if (invoke.ArgumentList == null)
				return "";
			List<string> parts = new List<string>();
			int index = 0;
			foreach (ArgumentSyntax argument in invoke.ArgumentList.Arguments)
			{
				IOperation op = model != null ? SafeGetOperation(model, argument.Expression) : null;
				string kind = op != null ? op.Kind.ToString() : "SyntaxOnly";
				parts.Add(index.ToString(CultureInfo.InvariantCulture) + ":" + kind + ":" + Compact(argument.Expression.ToString()));
				index++;
			}
			return string.Join(",", parts);
		}

		private static string PropertyLiveness(IPropertySymbol property, IPropertyReferenceOperation reference)
		{
			_ = reference;
			return StreamMemberNames.Contains(property.Name) ? "lazy" : "property";
		}

		private static string PropertyLivenessSyntax(PropertyDeclarationSyntax prop)
		{
			string text = prop.ToString();
			if (text.IndexOf("??=", StringComparison.Ordinal) >= 0 || text.IndexOf("??", StringComparison.Ordinal) >= 0)
				return "lazy";
			if (text.IndexOf("liveSeed", StringComparison.Ordinal) >= 0 || text.IndexOf("_lastSeed", StringComparison.Ordinal) >= 0 || text.IndexOf("_genRandSeed", StringComparison.Ordinal) >= 0)
				return "conditional";
			if (text.IndexOf("seed !=", StringComparison.Ordinal) >= 0 || text.IndexOf("seed!=", StringComparison.Ordinal) >= 0)
				return "conditional";
			return "property";
		}

		private static bool LooksLikeStreamTarget(string text)
		{
			return text == "rand"
				|| text.EndsWith(".rand", StringComparison.Ordinal)
				|| text == "genRand"
				|| text.EndsWith(".genRand", StringComparison.Ordinal)
				|| text == "_rand"
				|| text.EndsWith("._rand", StringComparison.Ordinal)
				|| text == "_genRand"
				|| text.EndsWith("._genRand", StringComparison.Ordinal)
				|| text == "backing"
				|| text.EndsWith(".backing", StringComparison.Ordinal)
				|| text == "TmlMain.rand"
				|| text == "BaseMain.rand"
				|| text == "Main.rand"
				|| text == "WorldGen.genRand"
				|| text == "FixtureWorldGen.genRand";
		}

		private static bool HasAttribute(SyntaxList<AttributeListSyntax> lists, string name)
		{
			foreach (AttributeListSyntax list in lists)
			{
				foreach (AttributeSyntax attr in list.Attributes)
				{
					string text = attr.Name.ToString();
					if (text == name || text.EndsWith("." + name, StringComparison.Ordinal))
						return true;
				}
			}
			return false;
		}

		private static long? ConstantValue(ExpressionSyntax expression, SemanticModel model)
		{
			if (expression == null)
				return null;
			if (model != null)
			{
				try
				{
					Optional<object> constant = model.GetConstantValue(expression);
					if (constant.HasValue)
						return ConvertToInt64(constant.Value);
				}
				catch (Exception)
				{
				}
			}
			LiteralExpressionSyntax literal = expression as LiteralExpressionSyntax;
			if (literal != null && literal.Token.Value != null)
				return ConvertToInt64(literal.Token.Value);
			PrefixUnaryExpressionSyntax unary = expression as PrefixUnaryExpressionSyntax;
			if (unary != null && unary.IsKind(SyntaxKind.UnaryMinusExpression))
			{
				long? inner = ConstantValue(unary.Operand, model);
				if (inner.HasValue)
					return -inner.Value;
			}
			return null;
		}

		private static long? ConvertToInt64(object value)
		{
			try
			{
				if (value == null)
					return null;
				return Convert.ToInt64(value, CultureInfo.InvariantCulture);
			}
			catch (Exception)
			{
				return null;
			}
		}

		private static ByteSpan SpanForSyntax(SyntaxNode syntax, ParsedSource source)
		{
			TextSpan span = syntax.Span;
			if (span.Length <= 0)
				span = syntax.FullSpan;
			int start = Utf8.GetByteCount(source.Text.AsSpan(0, span.Start));
			int end = start + Utf8.GetByteCount(source.Text.AsSpan(span.Start, span.Length));
			if (start < 0 || end > source.Utf8.Length || start >= end)
				throw new InvalidOperationException("UTF-8 span is outside " + source.RelativePath);
			return new ByteSpan(source.RelativePath, start, end, Sha256(source.Utf8.AsSpan(start, end - start)));
		}

		private static void AddUnresolved(CensusResult result, ByteSpan span, string classification, string reason)
		{
			result.Unresolved.Add(Dict(
				("classification", classification),
				("reason", reason),
				("candidate_virtual_set", classification == "closed_world_then_unresolved_open_world" || classification == "unresolved_open_world" ? "candidate_virtual_set" : ""),
				("unresolved_open_world", classification == "unresolved_open_world" || classification == "closed_world_then_unresolved_open_world" ? "unresolved_open_world" : ""),
				("relative_path", span.RelativePath),
				("start", span.Start),
				("end", span.End),
				("span_sha256", span.Sha256)));
		}

		private static void AddSpawn(CensusResult result, ByteSpan span, string kind, string detail)
		{
			result.SpawnRules.Add(Dict(
				("kind", kind),
				("detail", detail),
				("relative_path", span.RelativePath),
				("start", span.Start),
				("end", span.End),
				("span_sha256", span.Sha256)));
		}

		private static void AddUpdate(CensusResult result, ByteSpan span, int ordinal, string eventName, string callerDoc)
		{
			result.UpdateEvents.Add(Dict(
				("ordinal", ordinal),
				("event", eventName),
				("caller", callerDoc ?? ""),
				("relative_path", span.RelativePath),
				("start", span.Start),
				("end", span.End),
				("span_sha256", span.Sha256)));
		}

		private static JsonObject BuildOutput(CensusResult census)
		{
			JsonObject root = new JsonObject();
			root["sources"] = ToArray(census.Sources);
			root["methods"] = ToArray(census.Methods);
			root["cfgs"] = ToArray(census.Cfgs);
			root["call_sites"] = ToArray(census.CallSites);
			root["field_access"] = ToArray(census.FieldAccess);
			root["property_access"] = ToArray(census.PropertyAccess);
			root["named_constants"] = ToArray(census.NamedConstants);
			root["setdefaults"] = ToArray(census.SetDefaults);
			root["rng_streams"] = ToArray(census.RngStreams);
			root["rng_sites"] = ToArray(census.RngSites);
			root["spawn_rules"] = ToArray(census.SpawnRules);
			root["update_events"] = ToArray(census.UpdateEvents);
			root["unresolved"] = ToArray(census.Unresolved);
			return root;
		}

		private static JsonArray ToArray(List<Dictionary<string, object>> records)
		{
			JsonArray array = new JsonArray();
			foreach (Dictionary<string, object> record in records)
				array.Add(ToNode(record));
			return array;
		}

		private static JsonNode ToNode(object value)
		{
			if (value == null)
				return null;
			JsonNode node = value as JsonNode;
			if (node != null)
				return node;
			string s = value as string;
			if (s != null)
				return JsonValue.Create(s);
			if (value is bool)
				return JsonValue.Create((bool)value);
			if (value is int)
				return JsonValue.Create((int)value);
			if (value is long)
			{
				long l = (long)value;
				if (l >= int.MinValue && l <= int.MaxValue)
					return JsonValue.Create((int)l);
				return JsonValue.Create(l);
			}
			List<long> longs = value as List<long>;
			if (longs != null)
			{
				JsonArray arr = new JsonArray();
				foreach (long item in longs)
				{
					if (item >= int.MinValue && item <= int.MaxValue)
						arr.Add(JsonValue.Create((int)item));
					else
						arr.Add(JsonValue.Create(item));
				}
				return arr;
			}
			List<string> strings = value as List<string>;
			if (strings != null)
			{
				JsonArray arr = new JsonArray();
				foreach (string item in strings)
					arr.Add(JsonValue.Create(item));
				return arr;
			}
			List<Dictionary<string, object>> dicts = value as List<Dictionary<string, object>>;
			if (dicts != null)
				return ToArray(dicts);
			IDictionary<string, object> dict = value as IDictionary<string, object>;
			if (dict != null)
			{
				JsonObject obj = new JsonObject();
				foreach (KeyValuePair<string, object> kv in dict)
					obj[kv.Key] = ToNode(kv.Value);
				return obj;
			}
			throw new InvalidOperationException("unsupported json type " + value.GetType().FullName);
		}

		private static Dictionary<string, object> Dict(params (string Key, object Value)[] pairs)
		{
			Dictionary<string, object> result = new Dictionary<string, object>(StringComparer.Ordinal);
			foreach ((string Key, object Value) pair in pairs)
				result[pair.Key] = pair.Value;
			return result;
		}

		private static void SortRecords(List<Dictionary<string, object>> records)
		{
			records.Sort(CompareRecords);
		}

		private static int CompareRecords(Dictionary<string, object> a, Dictionary<string, object> b)
		{
			int c = string.CompareOrdinal(GetString(a, "relative_path"), GetString(b, "relative_path"));
			if (c != 0)
				return c;
			c = GetInt(a, "start").CompareTo(GetInt(b, "start"));
			if (c != 0)
				return c;
			c = GetInt(a, "end").CompareTo(GetInt(b, "end"));
			if (c != 0)
				return c;
			c = string.CompareOrdinal(GetString(a, "documentation_id"), GetString(b, "documentation_id"));
			if (c != 0)
				return c;
			c = string.CompareOrdinal(GetString(a, "symbol"), GetString(b, "symbol"));
			if (c != 0)
				return c;
			c = string.CompareOrdinal(GetString(a, "kind"), GetString(b, "kind"));
			if (c != 0)
				return c;
			return string.CompareOrdinal(GetString(a, "classification"), GetString(b, "classification"));
		}

		private static string GetString(Dictionary<string, object> record, string key)
		{
			object value;
			if (!record.TryGetValue(key, out value) || value == null)
				return "";
			return Convert.ToString(value, CultureInfo.InvariantCulture);
		}

		private static int GetInt(Dictionary<string, object> record, string key)
		{
			object value;
			if (!record.TryGetValue(key, out value) || value == null)
				return 0;
			return Convert.ToInt32(value, CultureInfo.InvariantCulture);
		}

		private static string Compact(string text)
		{
			StringBuilder builder = new StringBuilder(text.Length);
			bool space = false;
			foreach (char ch in text)
			{
				if (char.IsWhiteSpace(ch))
				{
					space = true;
					continue;
				}
				if (space && builder.Length > 0)
					builder.Append(' ');
				space = false;
				builder.Append(ch);
			}
			return builder.ToString();
		}

		private static string Sha256(byte[] data)
		{
			return Sha256(data.AsSpan());
		}

		private static string Sha256(ReadOnlySpan<byte> data)
		{
			byte[] hash = SHA256.HashData(data);
			StringBuilder builder = new StringBuilder(hash.Length * 2);
			for (int i = 0; i < hash.Length; i++)
				builder.Append(hash[i].ToString("x2", CultureInfo.InvariantCulture));
			return builder.ToString();
		}

		private sealed class ParsedSource
		{
			internal ParsedSource(string relativePath, byte[] utf8, string text, SyntaxTree tree, string sha256)
			{
				RelativePath = relativePath;
				Utf8 = utf8;
				Text = text;
				Tree = tree;
				Sha256 = sha256;
			}

			internal string RelativePath { get; }
			internal byte[] Utf8 { get; }
			internal string Text { get; }
			internal SyntaxTree Tree { get; }
			internal string Sha256 { get; }
		}

		private sealed class ProjectCompilation
		{
			internal ProjectCompilation(string projectId, string projectPath, CSharpParseOptions parseOptions, CSharpCompilation compilation, List<ParsedSource> sources)
			{
				ProjectId = projectId;
				ProjectPath = projectPath;
				ParseOptions = parseOptions;
				Compilation = compilation;
				Sources = sources;
			}

			internal string ProjectId { get; }
			internal string ProjectPath { get; }
			internal CSharpParseOptions ParseOptions { get; }
			internal CSharpCompilation Compilation { get; }
			internal List<ParsedSource> Sources { get; }
		}

		private sealed class CensusResult
		{
			internal List<Dictionary<string, object>> Sources = new List<Dictionary<string, object>>();
			internal List<Dictionary<string, object>> Methods = new List<Dictionary<string, object>>();
			internal List<Dictionary<string, object>> Cfgs = new List<Dictionary<string, object>>();
			internal List<Dictionary<string, object>> CallSites = new List<Dictionary<string, object>>();
			internal List<Dictionary<string, object>> FieldAccess = new List<Dictionary<string, object>>();
			internal List<Dictionary<string, object>> PropertyAccess = new List<Dictionary<string, object>>();
			internal List<Dictionary<string, object>> NamedConstants = new List<Dictionary<string, object>>();
			internal List<Dictionary<string, object>> SetDefaults = new List<Dictionary<string, object>>();
			internal List<Dictionary<string, object>> RngStreams = new List<Dictionary<string, object>>();
			internal List<Dictionary<string, object>> RngSites = new List<Dictionary<string, object>>();
			internal List<Dictionary<string, object>> SpawnRules = new List<Dictionary<string, object>>();
			internal List<Dictionary<string, object>> UpdateEvents = new List<Dictionary<string, object>>();
			internal List<Dictionary<string, object>> Unresolved = new List<Dictionary<string, object>>();
		}

		private sealed class NamedConstant
		{
			internal string Qualified;
			internal string Name;
			internal string DocId;
			internal long? Value;
		}

		private readonly struct ByteSpan
		{
			internal ByteSpan(string relativePath, int start, int end, string sha256)
			{
				RelativePath = relativePath;
				Start = start;
				End = end;
				Sha256 = sha256;
			}

			internal string RelativePath { get; }
			internal int Start { get; }
			internal int End { get; }
			internal string Sha256 { get; }
		}
	}
}
