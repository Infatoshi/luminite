using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Security.Cryptography;
using System.Text;
using System.Text.Encodings.Web;
using System.Text.Json;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;
using Microsoft.CodeAnalysis.Text;

namespace TickCensusScanner
{
	internal static class Program
	{
		private const int SchemaVersion = 1;
		private const string Net80RefPack = "packs/Microsoft.NETCore.App.Ref/8.0.30/ref/net8.0";
		private static readonly UTF8Encoding Utf8 = new UTF8Encoding(encoderShouldEmitUTF8Identifier: false, throwOnInvalidBytes: true);

		private static readonly HashSet<string> RngApiNames = new HashSet<string>(StringComparer.Ordinal)
		{
			"Next", "NextBytes", "NextDouble", "NextFloat", "NextFloatDirection",
			"NextFromCollection", "NextFromList", "NextPair", "NextVector2Circular",
			"NextVector2CircularEdge", "NextVector2FromRectangle", "NextVector2Square",
			"NextVector2Unit", "RandomConsecutive", "RandomFloat", "RandomInt",
			"RandomNext", "RandomVector2", "RandomVector2D", "Sample", "SelectRandom",
			"SetSeed", "NextSeed", "WithModifier", "CreateWithRandomSeed"
		};

		private static readonly HashSet<string> RngTypeNames = new HashSet<string>(StringComparer.Ordinal)
		{
			"FastRandom", "Random", "UnifiedRandom"
		};

		private static readonly HashSet<string> EntityTypeNames = new HashSet<string>(StringComparer.Ordinal)
		{
			"Chest", "Dust", "Gore", "Item", "Liquid", "NPC", "Player", "Projectile", "Sign", "Tile", "TileEntity"
		};

		private static readonly string[] PresentationPrefixes =
		{
			"Microsoft.Xna.Framework.Graphics",
			"Terraria.Audio",
			"Terraria.Chat",
			"Terraria.Cinematics",
			"Terraria.GameContent.RGB",
			"Terraria.GameContent.Shaders",
			"Terraria.GameContent.Skies",
			"Terraria.GameContent.UI",
			"Terraria.Graphics",
			"Terraria.Map",
			"Terraria.UI"
		};

		private static readonly HashSet<string> PresentationTypes = new HashSet<string>(StringComparer.Ordinal)
		{
			"Terraria.Cloud", "Terraria.CombatText", "Terraria.Lighting", "Terraria.PopupText",
			"Terraria.Star", "Terraria.WaterfallManager"
		};

		private static readonly HashSet<string> PresentationTypeNames = new HashSet<string>(StringComparer.Ordinal)
		{
			"ArmorShaderData", "Asset", "BlendState", "DynamicSpriteFont", "Effect", "RasterizerState",
			"RenderTarget2D", "SamplerState", "SoundEffect", "SoundEffectInstance", "SoundStyle",
			"SpriteBatch", "SpriteFont", "Texture", "Texture2D", "VertexBuffer"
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
			["NPCSpawnParams"] = "Terraria.NPCSpawnParams",
			["Stopwatch"] = "System.Diagnostics.Stopwatch",
			["Vector2"] = "Microsoft.Xna.Framework.Vector2"
		};

		private static int Main(string[] args)
		{
			string confPath = null;
			for (int i = 0; i < args.Length; i++)
			{
				if (args[i] == "--conf")
				{
					if (i + 1 >= args.Length)
						return Fail("missing value for --conf");
					confPath = args[++i];
					continue;
				}
				return Fail("unknown argument " + args[i]);
			}
			if (string.IsNullOrEmpty(confPath))
				return Fail("--conf is required");

			try
			{
				Dictionary<string, string> conf = ReadConf(confPath);
				Run(conf);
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

		private static Dictionary<string, string> ReadConf(string path)
		{
			string full = Path.GetFullPath(path);
			if (!File.Exists(full))
				throw new InvalidOperationException("missing conf: " + full);
			Dictionary<string, string> conf = new Dictionary<string, string>(StringComparer.Ordinal);
			foreach (string rawLine in File.ReadAllLines(full, Utf8))
			{
				string line = rawLine.Trim();
				if (line.Length == 0 || line[0] == '#')
					continue;
				int eq = line.IndexOf('=');
				if (eq <= 0)
					throw new InvalidOperationException("bad conf line: " + line);
				string key = line.Substring(0, eq).Trim();
				string value = line.Substring(eq + 1).Trim();
				conf[key] = value;
			}
			return conf;
		}

		private static string Conf(Dictionary<string, string> conf, string key, string fallback)
		{
			string value;
			if (conf.TryGetValue(key, out value) && !string.IsNullOrEmpty(value))
				return value;
			return fallback;
		}

		private static void Run(Dictionary<string, string> conf)
		{
			string cwd = Directory.GetCurrentDirectory();
			string repo = Path.GetFullPath(Conf(conf, "repo", cwd));
			string policyPath = Path.GetFullPath(Conf(conf, "policy", Path.Combine(repo, "oracle/census/tick_census_policy.json")));
			string outputDir = Path.GetFullPath(Conf(conf, "output_dir", Path.Combine(repo, "out/cs/tick/census-v1")));
			string dotnetPath = Path.GetFullPath(Conf(conf, "dotnet", Path.Combine(Environment.GetEnvironmentVariable("HOME") ?? "/", "dotnet/dotnet")));
			if (!File.Exists(policyPath))
				throw new InvalidOperationException("missing policy: " + policyPath);
			Directory.CreateDirectory(outputDir);

			using JsonDocument policyDoc = JsonDocument.Parse(File.ReadAllBytes(policyPath));
			JsonElement policy = policyDoc.RootElement;
			ProjectCompilation project = CreateCompilation(repo, policy, DotnetRoot(dotnetPath));
			CensusData census = Analyze(project, policy);
			WriteOutputs(outputDir, census, project);
			Console.Error.WriteLine("tick census wrote " + outputDir);
		}

		private static string DotnetRoot(string dotnetPath)
		{
			string full = Path.GetFullPath(dotnetPath);
			if (File.Exists(full))
				return Path.GetDirectoryName(full);
			return full;
		}

		private static ProjectCompilation CreateCompilation(string repoRoot, JsonElement policy, string dotnetRoot)
		{
			JsonElement scope = policy.GetProperty("scope");
			string projectPath = scope.GetProperty("project_path").GetString();
			HashSet<string> exclude = new HashSet<string>(StringComparer.Ordinal);
			if (scope.TryGetProperty("exclude_names", out JsonElement excludeEl))
			{
				foreach (JsonElement item in excludeEl.EnumerateArray())
					exclude.Add(item.GetString());
			}
			List<string> sources = new List<string>();
			HashSet<string> seen = new HashSet<string>(StringComparer.Ordinal);
			foreach (JsonElement globEl in scope.GetProperty("source_globs").EnumerateArray())
			{
				string glob = globEl.GetString().Replace('/', Path.DirectorySeparatorChar);
				string dirRel = Path.GetDirectoryName(glob);
				string pattern = Path.GetFileName(glob);
				string dirAbs = Path.Combine(repoRoot, dirRel ?? "");
				if (!Directory.Exists(dirAbs))
					throw new InvalidOperationException("missing source directory: " + dirAbs);
				string[] files = Directory.GetFiles(dirAbs, pattern, SearchOption.TopDirectoryOnly);
				Array.Sort(files, StringComparer.Ordinal);
				foreach (string abs in files)
				{
					string name = Path.GetFileName(abs);
					if (exclude.Contains(name))
						continue;
					string rel = RelPath(repoRoot, abs);
					if (seen.Add(rel))
						sources.Add(rel);
				}
			}
			if (sources.Count == 0)
				throw new InvalidOperationException("policy matched no sources");
			sources.Sort(StringComparer.Ordinal);
			Console.Error.WriteLine("compiling " + sources.Count.ToString(CultureInfo.InvariantCulture) + " sources");

			List<string> symbols = new List<string>();
			foreach (JsonElement item in scope.GetProperty("parse_symbols").EnumerateArray())
				symbols.Add(item.GetString());
			CSharpParseOptions parseOptions = new CSharpParseOptions(LanguageVersion.CSharp12, DocumentationMode.Parse, SourceCodeKind.Regular, symbols);
			MetadataReference[] references = LoadReferences(repoRoot, dotnetRoot);
			return ParseSources(projectPath, repoRoot, sources, parseOptions, references);
		}

		private static MetadataReference[] LoadReferences(string repoRoot, string dotnetRoot)
		{
			string directory = Path.Combine(dotnetRoot, Net80RefPack.Replace('/', Path.DirectorySeparatorChar));
			if (!Directory.Exists(directory))
				throw new InvalidOperationException("missing net8.0 reference pack: " + directory);
			List<string> files = new List<string>(Directory.GetFiles(directory, "*.dll"));
			string fna = Path.Combine(repoRoot, "oracle/decompiled/FNA/bin/Release/net8.0/FNA.dll");
			string reLogic = Path.Combine(repoRoot, "oracle/decompiled/src/tModLoader/ReLogic/bin/Release/net8.0/ReLogic.dll");
			if (File.Exists(fna))
				files.Add(fna);
			if (File.Exists(reLogic))
				files.Add(reLogic);
			files.Sort(StringComparer.Ordinal);
			MetadataReference[] references = new MetadataReference[files.Count];
			for (int i = 0; i < files.Count; i++)
				references[i] = MetadataReference.CreateFromFile(files[i]);
			return references;
		}

		private static ProjectCompilation ParseSources(string projectPath, string repoRoot, List<string> sources, CSharpParseOptions parseOptions, MetadataReference[] references)
		{
			List<ParsedSource> parsed = new List<ParsedSource>(sources.Count);
			List<SyntaxTree> trees = new List<SyntaxTree>(sources.Count);
			foreach (string relative in sources)
			{
				string absolute = Path.Combine(repoRoot, relative);
				byte[] utf8 = File.ReadAllBytes(absolute);
				string text = Utf8.GetString(utf8);
				SyntaxTree tree = CSharpSyntaxTree.ParseText(SourceText.From(text, Utf8), parseOptions, path: relative);
				parsed.Add(new ParsedSource(relative, utf8, text, tree, Sha256(utf8)));
				trees.Add(tree);
			}
			CSharpCompilation compilation = CSharpCompilation.Create(
				assemblyName: "TerrariaTickCensus",
				syntaxTrees: trees,
				references: references,
				options: new CSharpCompilationOptions(
					OutputKind.DynamicallyLinkedLibrary,
					checkOverflow: false,
					allowUnsafe: true,
					concurrentBuild: false,
					deterministic: true,
					nullableContextOptions: NullableContextOptions.Disable));
			Console.Error.WriteLine("parsed " + parsed.Count.ToString(CultureInfo.InvariantCulture) + " trees");
			return new ProjectCompilation(projectPath, compilation, parsed);
		}

		private static CensusData Analyze(ProjectCompilation project, JsonElement policy)
		{
			CensusData data = new CensusData();
			data.PolicySha256 = "";
			foreach (ParsedSource source in project.Sources)
			{
				data.Sources.Add(new SourceRecord
				{
					RelativePath = source.RelativePath,
					Sha256 = source.Sha256,
					Utf8Length = source.Utf8.Length
				});
			}
			data.Sources.Sort((a, b) => string.CompareOrdinal(a.RelativePath, b.RelativePath));

			Console.Error.WriteLine("building method index");
			MethodIndex index = BuildMethodIndex(project);
			Console.Error.WriteLine("indexed " + index.ByKey.Count.ToString(CultureInfo.InvariantCulture) + " methods");
			Dictionary<string, long> npcIdNames = CollectIdConstants(index, "NPCID");
			Dictionary<string, long> projIdNames = CollectIdConstants(index, "ProjectileID");
			Dictionary<long, string> npcStyleNames = CollectStyleNames(index, "NPCAIStyleID");
			Dictionary<long, string> projStyleNames = CollectStyleNames(index, "ProjAIStyleID");

			JsonElement roots = policy.GetProperty("roots");
			MethodDecl doUpdate = RequireRoot(index, roots.GetProperty("do_update_in_world"));
			MethodDecl playerUpdate = RequireRoot(index, roots.GetProperty("player_update"));
			MethodDecl npcUpdate = RequireRoot(index, roots.GetProperty("npc_update"));
			MethodDecl npcInner = index.FindByName("Terraria.NPC", "UpdateNPC_Inner") ?? npcUpdate;
			MethodDecl npcAi = RequireRoot(index, roots.GetProperty("npc_ai"));
			MethodDecl projAi = RequireRoot(index, roots.GetProperty("projectile_ai"));
			MethodDecl npcDefaults = RequireRoot(index, roots.GetProperty("npc_defaults"));
			MethodDecl projDefaults = RequireRoot(index, roots.GetProperty("projectile_defaults"));

			data.Phases = ExtractWorldPhases(doUpdate, playerUpdate, npcInner);
			WalkClosure(project, index, policy, doUpdate, data);
			data.NpcStyles = ExtractAiStyles(index, npcAi, npcDefaults, npcIdNames, npcStyleNames);
			data.ProjectileStyles = ExtractAiStyles(index, projAi, projDefaults, projIdNames, projStyleNames);
			ClassifyFields(data);
			return data;
		}

		private static MethodIndex BuildMethodIndex(ProjectCompilation project)
		{
			MethodIndex index = new MethodIndex();
			foreach (ParsedSource source in project.Sources)
			{
				SemanticModel model = project.Compilation.GetSemanticModel(source.Tree, true);
				index.Models[source.Tree] = model;
				index.Sources[source.Tree] = source;
				foreach (MethodDeclarationSyntax method in source.Tree.GetCompilationUnitRoot().DescendantNodes().OfType<MethodDeclarationSyntax>())
				{
					MethodDecl decl = new MethodDecl
					{
						Syntax = method,
						Source = source,
						Model = model,
						Name = method.Identifier.ValueText,
						TypeName = ContainingTypeName(method),
						ParameterTypes = method.ParameterList.Parameters.Select(p => NormalizeType(p.Type)).ToList()
					};
					index.ByKey[decl.Key] = decl;
					List<MethodDecl> list;
					if (!index.ByTypeName.TryGetValue(decl.TypeName + "." + decl.Name, out list))
					{
						list = new List<MethodDecl>();
						index.ByTypeName[decl.TypeName + "." + decl.Name] = list;
					}
					list.Add(decl);
					string simple = SimpleName(decl.TypeName) + "." + decl.Name;
					if (!index.ByTypeName.ContainsKey(simple))
						index.ByTypeName[simple] = list;
				}
			}
			return index;
		}

		private static MethodDecl RequireRoot(MethodIndex index, JsonElement root)
		{
			string typeName = root.GetProperty("type").GetString();
			string methodName = root.GetProperty("method").GetString();
			List<string> expected = root.GetProperty("parameter_types").EnumerateArray().Select(x => x.GetString()).ToList();
			string sourcePath = root.GetProperty("source_path").GetString();
			List<MethodDecl> list;
			if (!index.ByTypeName.TryGetValue(typeName + "." + methodName, out list))
				throw new InvalidOperationException("missing root " + typeName + "." + methodName);
			foreach (MethodDecl decl in list)
			{
				if (decl.Source.RelativePath != sourcePath)
					continue;
				if (!decl.ParameterTypes.SequenceEqual(expected))
					continue;
				return decl;
			}
			foreach (MethodDecl decl in list)
			{
				if (decl.ParameterTypes.Count == expected.Count)
					return decl;
			}
			throw new InvalidOperationException("root signature miss " + typeName + "." + methodName);
		}

		private static Dictionary<string, long> CollectIdConstants(MethodIndex index, string typeName)
		{
			Dictionary<string, long> map = new Dictionary<string, long>(StringComparer.Ordinal);
			foreach (ParsedSource source in index.Sources.Values)
			{
				foreach (TypeDeclarationSyntax typeDecl in source.Tree.GetCompilationUnitRoot().DescendantNodes().OfType<TypeDeclarationSyntax>())
				{
					if (typeDecl.Identifier.ValueText != typeName)
						continue;
					string qualified = ContainingTypeName(typeDecl);
					foreach (FieldDeclarationSyntax field in typeDecl.Members.OfType<FieldDeclarationSyntax>())
					{
						if (!field.Modifiers.Any(SyntaxKind.ConstKeyword))
							continue;
						foreach (VariableDeclaratorSyntax variable in field.Declaration.Variables)
						{
							long? value = LiteralLong(variable.Initializer != null ? variable.Initializer.Value : null);
							if (!value.HasValue)
								continue;
							map[variable.Identifier.ValueText] = value.Value;
							map[typeName + "." + variable.Identifier.ValueText] = value.Value;
							map[qualified + "." + variable.Identifier.ValueText] = value.Value;
						}
					}
				}
			}
			return map;
		}

		private static Dictionary<long, string> CollectStyleNames(MethodIndex index, string typeName)
		{
			Dictionary<long, string> map = new Dictionary<long, string>();
			foreach (ParsedSource source in index.Sources.Values)
			{
				foreach (TypeDeclarationSyntax typeDecl in source.Tree.GetCompilationUnitRoot().DescendantNodes().OfType<TypeDeclarationSyntax>())
				{
					if (typeDecl.Identifier.ValueText != typeName)
						continue;
					foreach (FieldDeclarationSyntax field in typeDecl.Members.OfType<FieldDeclarationSyntax>())
					{
						if (!field.Modifiers.Any(SyntaxKind.ConstKeyword))
							continue;
						foreach (VariableDeclaratorSyntax variable in field.Declaration.Variables)
						{
							long? value = LiteralLong(variable.Initializer != null ? variable.Initializer.Value : null);
							if (!value.HasValue)
								continue;
							if (!map.ContainsKey(value.Value))
								map[value.Value] = variable.Identifier.ValueText;
						}
					}
				}
			}
			return map;
		}

		private static List<PhaseRecord> ExtractWorldPhases(MethodDecl doUpdate, MethodDecl playerUpdate, MethodDecl npcInner)
		{
			List<PhaseRecord> phases = new List<PhaseRecord>();
			if (doUpdate.Syntax.Body == null)
				throw new InvalidOperationException("DoUpdateInWorld has no body");
			foreach (SyntaxNode node in OwnDescendants(doUpdate.Syntax.Body))
			{
				ForStatementSyntax loop = node as ForStatementSyntax;
				if (loop != null)
				{
					PhaseRecord fromLoop = PhaseFromLoop(loop, doUpdate);
					if (fromLoop != null && IsLive(loop) && !HasPhase(phases, fromLoop.Name))
						phases.Add(fromLoop);
					continue;
				}
				InvocationExpressionSyntax invoke = node as InvocationExpressionSyntax;
				if (invoke == null)
					continue;
				if (!IsLive(invoke))
					continue;
				string invoked = InvokedName(invoke);
				string receiver = ReceiverText(invoke);
				PhaseRecord phase = PhaseFromCall(invoked, receiver, invoke, doUpdate);
				if (phase != null && !HasPhase(phases, phase.Name))
					phases.Add(phase);
			}
			phases.Sort((a, b) => a.LineStart.CompareTo(b.LineStart));
			foreach (PhaseRecord phase in phases)
			{
				if (phase.Name == "player")
					phase.Subphases = ExtractPlayerSubphases(playerUpdate);
				if (phase.Name == "npc")
					phase.Subphases = ExtractNpcSubphases(npcInner);
			}
			return phases;
		}

		private static bool HasPhase(List<PhaseRecord> phases, string name)
		{
			foreach (PhaseRecord phase in phases)
			{
				if (phase.Name == name)
					return true;
			}
			return false;
		}

		private static PhaseRecord PhaseFromLoop(ForStatementSyntax loop, MethodDecl owner)
		{
			string text = Compact(loop.ToString());
			string name = null;
			string method = null;
			string loopKind = "once";
			if (text.IndexOf(".UpdateNPC(", StringComparison.Ordinal) >= 0)
			{
				name = "npc";
				method = "Terraria.NPC.UpdateNPC";
				loopKind = "per_npc_slot";
			}
			else if (text.IndexOf("player[", StringComparison.Ordinal) >= 0 && text.IndexOf(".Update(", StringComparison.Ordinal) >= 0)
			{
				name = "player";
				method = "Terraria.Player.Update";
				loopKind = "per_player_slot";
			}
			else if (text.IndexOf("projectile[", StringComparison.Ordinal) >= 0 && text.IndexOf(".Update(", StringComparison.Ordinal) >= 0)
			{
				name = "projectile";
				method = "Terraria.Projectile.Update";
				loopKind = "per_projectile_slot";
			}
			else if (text.IndexOf(".UpdateItem(", StringComparison.Ordinal) >= 0)
			{
				name = "item";
				method = "Terraria.Item.UpdateItem";
				loopKind = "per_item_slot";
			}
			else if (text.IndexOf("gore[", StringComparison.Ordinal) >= 0 && text.IndexOf(".Update(", StringComparison.Ordinal) >= 0)
			{
				name = "gore";
				method = "Terraria.Gore.Update";
				loopKind = "per_gore_slot";
			}
			if (name == null)
				return null;
			FileLinePositionSpan span = loop.GetLocation().GetLineSpan();
			return new PhaseRecord
			{
				Name = name,
				Method = method,
				File = owner.Source.RelativePath,
				LineStart = span.StartLinePosition.Line + 1,
				LineEnd = span.EndLinePosition.Line + 1,
				Loop = loopKind,
				Condition = GuardText(loop)
			};
		}

		private static PhaseRecord PhaseFromCall(string invoked, string receiver, InvocationExpressionSyntax invoke, MethodDecl owner)
		{
			string name = null;
			string method = null;
			string loop = "once";
			if (invoked == "UpdateDust" && (receiver == "Dust" || receiver.EndsWith(".Dust", StringComparison.Ordinal)))
			{
				name = "dust";
				method = "Terraria.Dust.UpdateDust";
			}
			else if (invoked == "UpdateTime")
			{
				name = "time";
				method = "Terraria.Main.UpdateTime";
			}
			else if (invoked == "UpdateWorld" && (receiver == "WorldGen" || receiver.EndsWith(".WorldGen", StringComparison.Ordinal)))
			{
				name = "world";
				method = "Terraria.WorldGen.UpdateWorld";
			}
			else if (invoked == "UpdateInvasion")
			{
				name = "invasion";
				method = "Terraria.Main.UpdateInvasion";
			}
			else if (invoked == "UpdateCombatText" || invoked == "UpdateItemText")
			{
				name = "popup";
				method = receiver + "." + invoked;
			}
			else if (invoked == "SpawnNPC")
			{
				name = "spawn_npc";
				method = "Terraria.NPC.SpawnNPC";
			}
			if (name == null)
				return null;
			FileLinePositionSpan span = invoke.GetLocation().GetLineSpan();
			return new PhaseRecord
			{
				Name = name,
				Method = method,
				File = owner.Source.RelativePath,
				LineStart = span.StartLinePosition.Line + 1,
				LineEnd = span.EndLinePosition.Line + 1,
				Loop = loop,
				Condition = GuardText(invoke)
			};
		}

		private static List<PhaseRecord> ExtractPlayerSubphases(MethodDecl playerUpdate)
		{
			List<PhaseRecord> phases = new List<PhaseRecord>();
			if (playerUpdate.Syntax.Body == null)
				return phases;
			List<InvocationExpressionSyntax> updates = new List<InvocationExpressionSyntax>();
			foreach (SyntaxNode node in OwnDescendants(playerUpdate.Syntax.Body))
			{
				InvocationExpressionSyntax invoke = node as InvocationExpressionSyntax;
				if (invoke == null)
					continue;
				string name = InvokedName(invoke);
				if (name.Length >= 6 && name.StartsWith("Update", StringComparison.Ordinal) && name != "Update")
					updates.Add(invoke);
			}
			updates.Sort((a, b) => a.SpanStart.CompareTo(b.SpanStart));
			int bodyStart = playerUpdate.Syntax.Body.OpenBraceToken.GetLocation().GetLineSpan().StartLinePosition.Line + 1;
			int bodyEnd = playerUpdate.Syntax.Body.CloseBraceToken.GetLocation().GetLineSpan().StartLinePosition.Line + 1;
			int cursor = bodyStart + 1;
			foreach (InvocationExpressionSyntax invoke in updates)
			{
				FileLinePositionSpan span = invoke.GetLocation().GetLineSpan();
				int start = span.StartLinePosition.Line + 1;
				int end = span.EndLinePosition.Line + 1;
				if (start > cursor)
				{
					phases.Add(new PhaseRecord
					{
						Name = "block_" + cursor.ToString(CultureInfo.InvariantCulture) + "_" + (start - 1).ToString(CultureInfo.InvariantCulture),
						Method = "Terraria.Player.Update",
						File = playerUpdate.Source.RelativePath,
						LineStart = cursor,
						LineEnd = start - 1,
						Loop = "once",
						Condition = "",
						Kind = "block"
					});
				}
				phases.Add(new PhaseRecord
				{
					Name = InvokedName(invoke),
					Method = "Terraria.Player." + InvokedName(invoke),
					File = playerUpdate.Source.RelativePath,
					LineStart = start,
					LineEnd = end,
					Loop = "once",
					Condition = GuardText(invoke),
					Kind = "method"
				});
				cursor = end + 1;
			}
			if (cursor <= bodyEnd - 1)
			{
				phases.Add(new PhaseRecord
				{
					Name = "block_" + cursor.ToString(CultureInfo.InvariantCulture) + "_" + (bodyEnd - 1).ToString(CultureInfo.InvariantCulture),
					Method = "Terraria.Player.Update",
					File = playerUpdate.Source.RelativePath,
					LineStart = cursor,
					LineEnd = bodyEnd - 1,
					Loop = "once",
					Condition = "",
					Kind = "block"
				});
			}
			return phases;
		}

		private static List<PhaseRecord> ExtractNpcSubphases(MethodDecl npcInner)
		{
			List<PhaseRecord> phases = new List<PhaseRecord>();
			if (npcInner.Syntax.Body == null)
				return phases;
			InvocationExpressionSyntax aiCall = null;
			foreach (SyntaxNode node in OwnDescendants(npcInner.Syntax.Body))
			{
				InvocationExpressionSyntax invoke = node as InvocationExpressionSyntax;
				if (invoke == null)
					continue;
				if (InvokedName(invoke) == "AI" && ReceiverText(invoke) == "implicit_this")
				{
					aiCall = invoke;
					break;
				}
			}
			FileLinePositionSpan bodySpan = npcInner.Syntax.Body.GetLocation().GetLineSpan();
			int bodyStart = bodySpan.StartLinePosition.Line + 1;
			int bodyEnd = bodySpan.EndLinePosition.Line + 1;
			if (aiCall == null)
			{
				phases.Add(new PhaseRecord
				{
					Name = "body",
					Method = npcInner.TypeName + "." + npcInner.Name,
					File = npcInner.Source.RelativePath,
					LineStart = bodyStart,
					LineEnd = bodyEnd,
					Loop = "once",
					Condition = "",
					Kind = "block"
				});
				return phases;
			}
			FileLinePositionSpan aiSpan = aiCall.GetLocation().GetLineSpan();
			int aiLine = aiSpan.StartLinePosition.Line + 1;
			phases.Add(new PhaseRecord
			{
				Name = "pre_ai",
				Method = npcInner.TypeName + "." + npcInner.Name,
				File = npcInner.Source.RelativePath,
				LineStart = bodyStart,
				LineEnd = aiLine - 1,
				Loop = "once",
				Condition = "",
				Kind = "block"
			});
			phases.Add(new PhaseRecord
			{
				Name = "AI",
				Method = "Terraria.NPC.AI",
				File = npcInner.Source.RelativePath,
				LineStart = aiLine,
				LineEnd = aiSpan.EndLinePosition.Line + 1,
				Loop = "once",
				Condition = GuardText(aiCall),
				Kind = "method"
			});
			phases.Add(new PhaseRecord
			{
				Name = "post_ai",
				Method = npcInner.TypeName + "." + npcInner.Name,
				File = npcInner.Source.RelativePath,
				LineStart = aiSpan.EndLinePosition.Line + 2,
				LineEnd = bodyEnd,
				Loop = "once",
				Condition = "",
				Kind = "block"
			});
			return phases;
		}

		private static void WalkClosure(ProjectCompilation project, MethodIndex index, JsonElement policy, MethodDecl root, CensusData data)
		{
			Dictionary<string, List<string>> aliases = new Dictionary<string, List<string>>(StringComparer.Ordinal);
			if (policy.TryGetProperty("aliases", out JsonElement aliasEl))
			{
				foreach (JsonProperty property in aliasEl.EnumerateObject())
				{
					List<string> targets = new List<string>();
					foreach (JsonElement item in property.Value.EnumerateArray())
						targets.Add(item.GetString());
					aliases[property.Name] = targets;
				}
			}
			Queue<MethodDecl> queue = new Queue<MethodDecl>();
			HashSet<string> seen = new HashSet<string>(StringComparer.Ordinal);
			Enqueue(queue, seen, root);
			EnqueueAliases(index, aliases, queue, seen, root.TypeName + "." + root.Name);
			int scanned = 0;
			while (queue.Count > 0)
			{
				MethodDecl method = queue.Dequeue();
				ScanMethod(method, index, aliases, queue, seen, data);
				scanned++;
				if (scanned == 1 || scanned % 200 == 0)
					Console.Error.WriteLine("closure methods " + scanned.ToString(CultureInfo.InvariantCulture) + " queued " + queue.Count.ToString(CultureInfo.InvariantCulture));
			}
			Console.Error.WriteLine("closure done " + scanned.ToString(CultureInfo.InvariantCulture));
			_ = project;
		}

		private static void Enqueue(Queue<MethodDecl> queue, HashSet<string> seen, MethodDecl method)
		{
			if (method == null)
				return;
			if (!seen.Add(method.Key))
				return;
			queue.Enqueue(method);
		}

		private static void EnqueueAliases(MethodIndex index, Dictionary<string, List<string>> aliases, Queue<MethodDecl> queue, HashSet<string> seen, string typeMethod)
		{
			List<string> targets;
			if (!aliases.TryGetValue(typeMethod, out targets))
				return;
			foreach (string target in targets)
			{
				List<MethodDecl> list;
				if (!index.ByTypeName.TryGetValue(target, out list))
					continue;
				foreach (MethodDecl decl in list)
					Enqueue(queue, seen, decl);
			}
		}

		private static void ScanMethod(MethodDecl method, MethodIndex index, Dictionary<string, List<string>> aliases, Queue<MethodDecl> queue, HashSet<string> seen, CensusData data)
		{
			SyntaxNode body = (SyntaxNode)method.Syntax.Body ?? method.Syntax.ExpressionBody;
			if (body == null)
				return;
			foreach (SyntaxNode node in OwnDescendants(body))
			{
				InvocationExpressionSyntax invoke = node as InvocationExpressionSyntax;
				if (invoke != null)
				{
					HandleInvocation(invoke, method, index, aliases, queue, seen, data);
					continue;
				}
				HandleFieldNode(node, method, data);
			}
		}

		private static void HandleInvocation(InvocationExpressionSyntax invoke, MethodDecl caller, MethodIndex index, Dictionary<string, List<string>> aliases, Queue<MethodDecl> queue, HashSet<string> seen, CensusData data)
		{
			string invoked = InvokedName(invoke);
			string receiver = ReceiverText(invoke);
			IMethodSymbol symbol = null;
			try
			{
				SymbolInfo info = caller.Model.GetSymbolInfo(invoke);
				symbol = info.Symbol as IMethodSymbol ?? info.CandidateSymbols.OfType<IMethodSymbol>().FirstOrDefault();
			}
			catch (Exception)
			{
			}
			if (IsRngCall(invoke, symbol, receiver, invoked))
			{
				FileLinePositionSpan span = invoke.GetLocation().GetLineSpan();
				data.RngSites.Add(new RngSite
				{
					Receiver = receiver,
					Api = invoked,
					Method = caller.TypeName + "." + caller.Name,
					File = caller.Source.RelativePath,
					Line = span.StartLinePosition.Line + 1,
					GuardedByDedServ = HasAncestorKeyword(invoke, "dedServ"),
					GuardedByNetMode = HasAncestorKeyword(invoke, "netMode")
				});
			}
			string inferred = InferReceiverType(receiver, caller.TypeName);
			if (symbol != null && symbol.ContainingType != null)
			{
				string typeName = symbol.ContainingType.ToDisplayString(SymbolDisplayFormat.FullyQualifiedFormat).Replace("global::", string.Empty);
				Follow(index, aliases, queue, seen, typeName, symbol.Name);
			}
			if (inferred != null)
				Follow(index, aliases, queue, seen, inferred, invoked);
			Follow(index, aliases, queue, seen, caller.TypeName, invoked);
		}

		private static void Follow(MethodIndex index, Dictionary<string, List<string>> aliases, Queue<MethodDecl> queue, HashSet<string> seen, string typeName, string methodName)
		{
			string key = typeName + "." + methodName;
			List<MethodDecl> list;
			if (index.ByTypeName.TryGetValue(key, out list))
			{
				foreach (MethodDecl decl in list)
					Enqueue(queue, seen, decl);
			}
			string simple = SimpleName(typeName) + "." + methodName;
			if (index.ByTypeName.TryGetValue(simple, out list))
			{
				foreach (MethodDecl decl in list)
					Enqueue(queue, seen, decl);
			}
			EnqueueAliases(index, aliases, queue, seen, key);
			EnqueueAliases(index, aliases, queue, seen, "Terraria." + SimpleName(typeName) + "." + methodName);
		}

		private static void HandleFieldNode(SyntaxNode node, MethodDecl method, CensusData data)
		{
			ISymbol symbol = null;
			SyntaxNode syntax = null;
			if (node is IdentifierNameSyntax ident)
			{
				syntax = ident;
				symbol = SafeSymbol(method.Model, ident);
			}
			else if (node is MemberAccessExpressionSyntax member)
			{
				syntax = member;
				symbol = SafeSymbol(method.Model, member);
			}
			else
				return;
			IFieldSymbol field = symbol as IFieldSymbol;
			if (field == null)
				return;
			string declaring = field.ContainingType != null
				? field.ContainingType.ToDisplayString(SymbolDisplayFormat.FullyQualifiedFormat).Replace("global::", string.Empty)
				: "";
			string typeName = field.Type != null
				? field.Type.ToDisplayString(SymbolDisplayFormat.FullyQualifiedFormat).Replace("global::", string.Empty)
				: "unknown";
			string access = AccessKind(syntax);
			string key = declaring + "." + field.Name;
			FieldRecord record;
			if (!data.Fields.TryGetValue(key, out record))
			{
				record = new FieldRecord
				{
					DeclaringType = declaring,
					Name = field.Name,
					Type = typeName,
					IsStatic = field.IsStatic,
					IsEnum = field.Type != null && field.Type.TypeKind == TypeKind.Enum,
					Access = access
				};
				data.Fields[key] = record;
			}
			else
				record.Access = MergeAccess(record.Access, access);
			record.Methods.Add(method.TypeName + "." + method.Name);
		}

		private static ISymbol SafeSymbol(SemanticModel model, SyntaxNode node)
		{
			try
			{
				SymbolInfo info = model.GetSymbolInfo(node);
				if (info.Symbol != null)
					return info.Symbol;
				return info.CandidateSymbols.FirstOrDefault();
			}
			catch (Exception)
			{
				return null;
			}
		}

		private static string AccessKind(SyntaxNode syntax)
		{
			for (SyntaxNode current = syntax.Parent; current != null; current = current.Parent)
			{
				AssignmentExpressionSyntax assign = current as AssignmentExpressionSyntax;
				if (assign != null)
				{
					if (!IsLeftOf(assign.Left, syntax))
						return "read";
					if (assign.IsKind(SyntaxKind.SimpleAssignmentExpression))
						return "write";
					return "both";
				}
				if (current is PrefixUnaryExpressionSyntax prefix && (prefix.IsKind(SyntaxKind.PreIncrementExpression) || prefix.IsKind(SyntaxKind.PreDecrementExpression)))
					return "both";
				if (current is PostfixUnaryExpressionSyntax postfix && (postfix.IsKind(SyntaxKind.PostIncrementExpression) || postfix.IsKind(SyntaxKind.PostDecrementExpression)))
					return "both";
				if (current is ArgumentSyntax argument && argument.RefKindKeyword.IsKind(SyntaxKind.RefKeyword))
					return "both";
				if (current is ArgumentSyntax outArg && outArg.RefKindKeyword.IsKind(SyntaxKind.OutKeyword))
					return "write";
				if (current is InvocationExpressionSyntax || current is MemberAccessExpressionSyntax)
					continue;
				if (current is StatementSyntax || current is EqualsValueClauseSyntax)
					break;
			}
			return "read";
		}

		private static bool IsLeftOf(ExpressionSyntax left, SyntaxNode node)
		{
			return left == node || left.Contains(node);
		}

		private static string MergeAccess(string a, string b)
		{
			if (a == b)
				return a;
			if (a == "both" || b == "both")
				return "both";
			if ((a == "read" && b == "write") || (a == "write" && b == "read"))
				return "both";
			return "both";
		}

		private static bool IsRngCall(InvocationExpressionSyntax invoke, IMethodSymbol symbol, string receiver, string invoked)
		{
			if (!RngApiNames.Contains(invoked) && !(invoked.StartsWith("Random", StringComparison.Ordinal)))
				return false;
			if (LooksLikeRngReceiver(receiver))
				return true;
			if (symbol != null && symbol.ContainingType != null && RngTypeNames.Contains(symbol.ContainingType.Name))
				return true;
			return false;
		}

		private static bool LooksLikeRngReceiver(string receiver)
		{
			if (string.IsNullOrEmpty(receiver))
				return false;
			if (receiver == "rand" || receiver == "genRand" || receiver == "_rand" || receiver == "_genRand")
				return true;
			if (receiver.EndsWith(".rand", StringComparison.Ordinal) || receiver.EndsWith(".genRand", StringComparison.Ordinal))
				return true;
			if (receiver == "Main.rand" || receiver == "WorldGen.genRand")
				return true;
			if (receiver.IndexOf("FastRandom", StringComparison.Ordinal) >= 0)
				return true;
			if (receiver.IndexOf("UnifiedRandom", StringComparison.Ordinal) >= 0)
				return true;
			if (receiver.IndexOf("new Random", StringComparison.Ordinal) >= 0)
				return true;
			return false;
		}

		private static string InferReceiverType(string receiver, string containingType)
		{
			if (receiver == "implicit_this" || receiver == "this" || receiver == "base")
				return containingType;
			if (receiver == "Main" || receiver.StartsWith("Main.", StringComparison.Ordinal))
				return "Terraria.Main";
			if (receiver == "WorldGen" || receiver.StartsWith("WorldGen.", StringComparison.Ordinal))
				return "Terraria.WorldGen";
			if (receiver == "NPC" || receiver.StartsWith("NPC.", StringComparison.Ordinal) || receiver.StartsWith("npc[", StringComparison.Ordinal))
				return "Terraria.NPC";
			if (receiver == "Player" || receiver.StartsWith("player[", StringComparison.Ordinal))
				return "Terraria.Player";
			if (receiver == "Projectile" || receiver.StartsWith("projectile[", StringComparison.Ordinal))
				return "Terraria.Projectile";
			if (receiver == "Item" || receiver.StartsWith("item[", StringComparison.Ordinal))
				return "Terraria.Item";
			if (receiver == "Dust" || receiver.StartsWith("dust[", StringComparison.Ordinal))
				return "Terraria.Dust";
			if (receiver == "Gore" || receiver.StartsWith("gore[", StringComparison.Ordinal))
				return "Terraria.Gore";
			if (receiver == "Collision")
				return "Terraria.Collision";
			if (receiver == "Liquid")
				return "Terraria.Liquid";
			if (receiver == "Wiring")
				return "Terraria.Wiring";
			if (receiver == "Chest")
				return "Terraria.Chest";
			if (receiver == "Lighting")
				return "Terraria.Lighting";
			if (receiver == "SoundEngine" || receiver.EndsWith(".SoundEngine", StringComparison.Ordinal))
				return "Terraria.Audio.SoundEngine";
			return null;
		}

		private static List<AiStyleRecord> ExtractAiStyles(MethodIndex index, MethodDecl dispatch, MethodDecl defaults, Dictionary<string, long> idNames, Dictionary<long, string> styleNames)
		{
			Dictionary<long, AiStyleRecord> styles = new Dictionary<long, AiStyleRecord>();
			if (dispatch.Syntax.Body != null)
			{
				foreach (SyntaxNode node in OwnDescendants(dispatch.Syntax.Body))
				{
					IfStatementSyntax ifStmt = node as IfStatementSyntax;
					if (ifStmt == null)
						continue;
					long? style = StyleFromCondition(ifStmt.Condition);
					if (!style.HasValue)
						continue;
					FileLinePositionSpan span = ifStmt.GetLocation().GetLineSpan();
					string method = FirstAiMethod(ifStmt.Statement);
					AiStyleRecord record;
					if (!styles.TryGetValue(style.Value, out record))
					{
						string named;
						styleNames.TryGetValue(style.Value, out named);
						record = new AiStyleRecord
						{
							Style = style.Value,
							Name = named ?? "",
							Method = method,
							File = dispatch.Source.RelativePath,
							LineStart = span.StartLinePosition.Line + 1,
							LineEnd = span.EndLinePosition.Line + 1
						};
						styles[style.Value] = record;
					}
					else if ((string.IsNullOrEmpty(record.Method) || record.Method == "inline") && !string.IsNullOrEmpty(method) && method != "inline")
						record.Method = method;
				}
			}
			string prefix = defaults.TypeName + ".SetDefaults";
			foreach (KeyValuePair<string, List<MethodDecl>> pair in index.ByTypeName)
			{
				if (pair.Key != prefix && !pair.Key.StartsWith(prefix, StringComparison.Ordinal))
					continue;
				if (pair.Key.IndexOf("KeepPlayerInteraction", StringComparison.Ordinal) >= 0)
					continue;
				if (pair.Key.IndexOf("FromNetId", StringComparison.Ordinal) >= 0 || pair.Key.IndexOf("_ForNetId", StringComparison.Ordinal) >= 0)
					continue;
				foreach (MethodDecl method in pair.Value)
					CollectAiStyleAssignments(method, idNames, styleNames, styles);
			}
			List<AiStyleRecord> list = styles.Values.ToList();
			list.Sort((a, b) => a.Style.CompareTo(b.Style));
			foreach (AiStyleRecord record in list)
			{
				List<long> types = record.Types.ToList();
				types.Sort();
				record.Types.Clear();
				foreach (long typeId in types)
					record.Types.Add(typeId);
			}
			return list;
		}

		private static void CollectAiStyleAssignments(MethodDecl defaults, Dictionary<string, long> idNames, Dictionary<long, string> styleNames, Dictionary<long, AiStyleRecord> styles)
		{
			if (defaults.Syntax.Body == null)
				return;
			foreach (SyntaxNode node in OwnDescendants(defaults.Syntax.Body))
			{
				AssignmentExpressionSyntax assign = node as AssignmentExpressionSyntax;
				if (assign == null || !assign.IsKind(SyntaxKind.SimpleAssignmentExpression))
					continue;
				if (AssignedName(assign.Left) != "aiStyle")
					continue;
				long? style = LiteralLong(assign.Right);
				if (!style.HasValue)
					continue;
				List<long> types = TypesFromAncestors(assign, idNames);
				if (types.Count == 0)
					continue;
				AiStyleRecord record;
				if (!styles.TryGetValue(style.Value, out record))
				{
					string named;
					styleNames.TryGetValue(style.Value, out named);
					FileLinePositionSpan span = assign.GetLocation().GetLineSpan();
					record = new AiStyleRecord
					{
						Style = style.Value,
						Name = named ?? "",
						Method = "",
						File = defaults.Source.RelativePath,
						LineStart = span.StartLinePosition.Line + 1,
						LineEnd = span.EndLinePosition.Line + 1
					};
					styles[style.Value] = record;
				}
				foreach (long typeId in types)
					record.Types.Add(typeId);
			}
		}

		private static long? StyleFromCondition(ExpressionSyntax condition)
		{
			BinaryExpressionSyntax binary = StripParens(condition) as BinaryExpressionSyntax;
			if (binary == null || !binary.IsKind(SyntaxKind.EqualsExpression))
				return null;
			string left = Compact(binary.Left.ToString());
			if (left != "aiStyle" && left != "this.aiStyle")
				return null;
			return LiteralLong(binary.Right);
		}

		private static string FirstAiMethod(StatementSyntax statement)
		{
			foreach (InvocationExpressionSyntax invoke in statement.DescendantNodesAndSelf().OfType<InvocationExpressionSyntax>())
			{
				string name = InvokedName(invoke);
				if (name.StartsWith("AI_", StringComparison.Ordinal) || (name.StartsWith("AI", StringComparison.Ordinal) && name.Length > 2 && char.IsDigit(name[2])))
					return name;
			}
			return "inline";
		}

		private static List<long> TypesFromAncestors(SyntaxNode node, Dictionary<string, long> idNames)
		{
			HashSet<long> ids = new HashSet<long>();
			for (SyntaxNode current = node.Parent; current != null; current = current.Parent)
			{
				IfStatementSyntax ifStmt = current as IfStatementSyntax;
				if (ifStmt != null && ifStmt.Statement.Contains(node))
					CollectTypeIds(ifStmt.Condition, idNames, ids);
				if (current is MethodDeclarationSyntax)
					break;
			}
			return ids.ToList();
		}

		private static void CollectTypeIds(ExpressionSyntax expression, Dictionary<string, long> idNames, HashSet<long> ids)
		{
			if (expression == null)
				return;
			expression = StripParens(expression) as ExpressionSyntax ?? expression;
			BinaryExpressionSyntax binary = expression as BinaryExpressionSyntax;
			if (binary != null)
			{
				if (binary.IsKind(SyntaxKind.LogicalAndExpression) || binary.IsKind(SyntaxKind.LogicalOrExpression))
				{
					CollectRangeIds(expression, idNames, ids);
					CollectTypeIds(binary.Left, idNames, ids);
					CollectTypeIds(binary.Right, idNames, ids);
					return;
				}
				if (binary.IsKind(SyntaxKind.EqualsExpression))
				{
					string left = Compact(binary.Left.ToString());
					if (left == "type" || left == "Type" || left == "this.type")
					{
						long? value = ResolveId(binary.Right, idNames);
						if (value.HasValue)
							ids.Add(value.Value);
					}
					return;
				}
				if (binary.IsKind(SyntaxKind.GreaterThanOrEqualExpression) || binary.IsKind(SyntaxKind.LessThanOrEqualExpression) || binary.IsKind(SyntaxKind.GreaterThanExpression) || binary.IsKind(SyntaxKind.LessThanExpression))
				{
					CollectRangeIds(expression, idNames, ids);
					return;
				}
			}
			foreach (ExpressionSyntax child in expression.ChildNodes().OfType<ExpressionSyntax>())
				CollectTypeIds(child, idNames, ids);
		}

		private static void CollectRangeIds(ExpressionSyntax expression, Dictionary<string, long> idNames, HashSet<long> ids)
		{
			long? lo = null;
			long? hi = null;
			foreach (BinaryExpressionSyntax binary in expression.DescendantNodesAndSelf().OfType<BinaryExpressionSyntax>())
			{
				string left = Compact(binary.Left.ToString());
				if (left != "type" && left != "Type" && left != "this.type")
					continue;
				long? bound = ResolveId(binary.Right, idNames);
				if (!bound.HasValue)
					continue;
				if (binary.IsKind(SyntaxKind.GreaterThanOrEqualExpression))
					lo = bound;
				else if (binary.IsKind(SyntaxKind.GreaterThanExpression))
					lo = bound.Value + 1;
				else if (binary.IsKind(SyntaxKind.LessThanOrEqualExpression))
					hi = bound;
				else if (binary.IsKind(SyntaxKind.LessThanExpression))
					hi = bound.Value - 1;
			}
			if (!lo.HasValue || !hi.HasValue || hi.Value < lo.Value || hi.Value - lo.Value > 64)
				return;
			for (long i = lo.Value; i <= hi.Value; i++)
				ids.Add(i);
		}

		private static long? ResolveId(ExpressionSyntax expression, Dictionary<string, long> idNames)
		{
			long? literal = LiteralLong(expression);
			if (literal.HasValue)
				return literal;
			string text = Compact(expression.ToString());
			long named;
			if (idNames.TryGetValue(text, out named))
				return named;
			int dot = text.LastIndexOf('.');
			if (dot >= 0 && idNames.TryGetValue(text.Substring(dot + 1), out named))
				return named;
			return null;
		}

		private static void ClassifyFields(CensusData data)
		{
			foreach (FieldRecord field in data.Fields.Values)
			{
				string cls;
				string reason;
				if (IsPresentation(field))
				{
					cls = "presentation";
					reason = "no later simulation state or RNG depends on this visual type under dedServ";
				}
				else
				{
					cls = "simulation";
					reason = "tick closure reads or writes this field; when in doubt the field is simulation";
				}
				data.Classifications.Add(new ClassRecord
				{
					DeclaringType = field.DeclaringType,
					Name = field.Name,
					Class = cls,
					Reason = reason
				});
				if (!CanEncode(field.Type, field.IsEnum))
				{
					List<string> owners;
					if (!data.UnknownTypes.TryGetValue(field.Type, out owners))
					{
						owners = new List<string>();
						data.UnknownTypes[field.Type] = owners;
					}
					owners.Add(field.DeclaringType + "." + field.Name);
				}
			}
			data.Classifications.Sort((a, b) =>
			{
				int c = string.CompareOrdinal(a.DeclaringType, b.DeclaringType);
				if (c != 0)
					return c;
				return string.CompareOrdinal(a.Name, b.Name);
			});
		}

		private static bool IsPresentation(FieldRecord field)
		{
			if (PresentationTypes.Contains(field.DeclaringType))
				return true;
			foreach (string prefix in PresentationPrefixes)
			{
				if (field.DeclaringType.StartsWith(prefix, StringComparison.Ordinal))
					return true;
			}
			string simple = SimpleName(field.Type);
			if (PresentationTypeNames.Contains(simple))
				return true;
			if (field.Type.StartsWith("Microsoft.Xna.Framework.Graphics", StringComparison.Ordinal))
				return true;
			if (field.Type.StartsWith("Terraria.Graphics", StringComparison.Ordinal) || field.Type.StartsWith("Terraria.Audio", StringComparison.Ordinal))
				return true;
			if (simple == "SoundStyle" || field.Type.IndexOf("SoundStyle", StringComparison.Ordinal) >= 0)
				return true;
			return false;
		}

		private static bool CanEncode(string typeName, bool isEnum)
		{
			if (isEnum)
				return true;
			if (string.IsNullOrEmpty(typeName) || typeName == "unknown" || typeName == "?")
				return false;
			string t = typeName.TrimEnd('?');
			if (t.EndsWith("[]", StringComparison.Ordinal))
				return CanEncode(t.Substring(0, t.Length - 2), false);
			switch (t)
			{
				case "bool":
				case "byte":
				case "sbyte":
				case "short":
				case "ushort":
				case "char":
				case "int":
				case "uint":
				case "long":
				case "ulong":
				case "float":
				case "double":
				case "string":
				case "System.Boolean":
				case "System.Byte":
				case "System.SByte":
				case "System.Int16":
				case "System.UInt16":
				case "System.Char":
				case "System.Int32":
				case "System.UInt32":
				case "System.Int64":
				case "System.UInt64":
				case "System.Single":
				case "System.Double":
				case "System.String":
				case "Microsoft.Xna.Framework.Vector2":
				case "Microsoft.Xna.Framework.Rectangle":
				case "Microsoft.Xna.Framework.Color":
				case "Microsoft.Xna.Framework.Point":
				case "Terraria.Utilities.Vector2D":
				case "Terraria.DataStructures.Point16":
				case "Vector2":
				case "Vector2D":
				case "Rectangle":
				case "Color":
				case "Point":
				case "Point16":
					return true;
			}
			string simple = SimpleName(t);
			if (EntityTypeNames.Contains(simple))
				return true;
			if (t.StartsWith("Terraria.ID.", StringComparison.Ordinal))
				return true;
			return false;
		}

		private static void WriteOutputs(string outputDir, CensusData census, ProjectCompilation project)
		{
			int expectedNpc = 123;
			int expectedProj = 195;
			string npcNote = CountNote(census.NpcStyles, expectedNpc, "NPC.VanillaAI_Inner", "NPCAIStyleID");
			string projNote = CountNote(census.ProjectileStyles, expectedProj, "Projectile.VanillaAI", "ProjAIStyleID");

			Dictionary<string, object> phases = new Dictionary<string, object>(StringComparer.Ordinal);
			phases["schema_version"] = SchemaVersion;
			phases["assumptions"] = Dict(("dedServ", true), ("netMode", 0), ("gameMenu", false));
			phases["phases"] = census.Phases.Select(PhaseJson).ToList<object>();
			WriteJson(Path.Combine(outputDir, "phases.json"), phases);

			List<object> fields = new List<object>();
			foreach (FieldRecord field in SortedFields(census.Fields))
				fields.Add(FieldJson(field));
			Dictionary<string, object> fieldsRoot = new Dictionary<string, object>(StringComparer.Ordinal);
			fieldsRoot["schema_version"] = SchemaVersion;
			fieldsRoot["fields"] = fields;
			WriteJson(Path.Combine(outputDir, "fields.json"), fieldsRoot);

			List<object> classes = new List<object>();
			foreach (ClassRecord item in census.Classifications)
			{
				classes.Add(Dict(
					("declaring_type", item.DeclaringType),
					("name", item.Name),
					("class", item.Class),
					("reason", item.Reason)));
			}
			WriteJson(Path.Combine(outputDir, "classification.json"), Dict(("schema_version", SchemaVersion), ("fields", classes)));

			List<object> rng = new List<object>();
			census.RngSites.Sort((a, b) =>
			{
				int c = string.CompareOrdinal(a.File, b.File);
				if (c != 0)
					return c;
				c = a.Line.CompareTo(b.Line);
				if (c != 0)
					return c;
				return string.CompareOrdinal(a.Method, b.Method);
			});
			foreach (RngSite site in DedupRng(census.RngSites))
			{
				rng.Add(Dict(
					("receiver", site.Receiver),
					("api", site.Api),
					("method", site.Method),
					("file", site.File),
					("line", site.Line),
					("guarded_by_dedServ", site.GuardedByDedServ),
					("guarded_by_netMode", site.GuardedByNetMode)));
			}
			WriteJson(Path.Combine(outputDir, "rng.json"), Dict(("schema_version", SchemaVersion), ("sites", rng)));

			Dictionary<string, object> ai = new Dictionary<string, object>(StringComparer.Ordinal);
			ai["schema_version"] = SchemaVersion;
			ai["npc"] = Dict(
				("count", census.NpcStyles.Count),
				("expected", expectedNpc),
				("count_note", npcNote),
				("styles", census.NpcStyles.Select(AiJson).ToList<object>()));
			ai["projectile"] = Dict(
				("count", census.ProjectileStyles.Count),
				("expected", expectedProj),
				("count_note", projNote),
				("styles", census.ProjectileStyles.Select(AiJson).ToList<object>()));
			WriteJson(Path.Combine(outputDir, "ai_styles.json"), ai);

			List<object> unknown = new List<object>();
			List<string> typeNames = census.UnknownTypes.Keys.ToList();
			typeNames.Sort(StringComparer.Ordinal);
			foreach (string typeName in typeNames)
			{
				List<string> owners = census.UnknownTypes[typeName];
				owners.Sort(StringComparer.Ordinal);
				unknown.Add(Dict(("type", typeName), ("fields", owners.Distinct(StringComparer.Ordinal).ToList())));
			}
			WriteJson(Path.Combine(outputDir, "unknown_types.json"), Dict(("schema_version", SchemaVersion), ("types", unknown)));
			_ = project;
		}

		private static string CountNote(List<AiStyleRecord> styles, int expected, string dispatch, string idType)
		{
			int actual = styles.Count;
			if (actual == expected)
				return dispatch + " lists " + actual.ToString(CultureInfo.InvariantCulture) + " styles, matching " + idType + ".";
			List<long> ids = styles.Select(s => s.Style).ToList();
			ids.Sort();
			string extra = string.Join(",", ids.Where(id => dispatch.IndexOf("NPC", StringComparison.Ordinal) >= 0 ? (id < 0 || id > 122) : (id < 1 || id > 195)).Select(id => id.ToString(CultureInfo.InvariantCulture)));
			return dispatch + " lists " + actual.ToString(CultureInfo.InvariantCulture) + " distinct aiStyle values [" + ids[0].ToString(CultureInfo.InvariantCulture) + ".." + ids[ids.Count - 1].ToString(CultureInfo.InvariantCulture) + "]. " + idType + " names " + expected.ToString(CultureInfo.InvariantCulture) + " styles. Extra values: " + (string.IsNullOrEmpty(extra) ? "none" : extra) + ". This is the VanillaAI if (aiStyle == n) chain plus SetDefaults assignments, not a weakened matcher.";
		}

		private static List<FieldRecord> SortedFields(Dictionary<string, FieldRecord> fields)
		{
			List<FieldRecord> list = fields.Values.ToList();
			list.Sort((a, b) =>
			{
				int c = string.CompareOrdinal(a.DeclaringType, b.DeclaringType);
				if (c != 0)
					return c;
				c = string.CompareOrdinal(a.Name, b.Name);
				if (c != 0)
					return c;
				return a.IsStatic == b.IsStatic ? 0 : (a.IsStatic ? -1 : 1);
			});
			return list;
		}

		private static List<RngSite> DedupRng(List<RngSite> sites)
		{
			List<RngSite> result = new List<RngSite>();
			HashSet<string> seen = new HashSet<string>(StringComparer.Ordinal);
			foreach (RngSite site in sites)
			{
				string key = site.File + ":" + site.Line.ToString(CultureInfo.InvariantCulture) + ":" + site.Method + ":" + site.Api + ":" + site.Receiver;
				if (seen.Add(key))
					result.Add(site);
			}
			return result;
		}

		private static Dictionary<string, object> PhaseJson(PhaseRecord phase)
		{
			Dictionary<string, object> obj = Dict(
				("name", phase.Name),
				("kind", string.IsNullOrEmpty(phase.Kind) ? "phase" : phase.Kind),
				("method", phase.Method),
				("file", phase.File),
				("line_start", phase.LineStart),
				("line_end", phase.LineEnd),
				("loop", phase.Loop),
				("condition", phase.Condition ?? ""));
			if (phase.Subphases != null && phase.Subphases.Count > 0)
				obj["subphases"] = phase.Subphases.Select(PhaseJson).ToList<object>();
			return obj;
		}

		private static Dictionary<string, object> FieldJson(FieldRecord field)
		{
			List<string> methods = field.Methods.ToList();
			methods.Sort(StringComparer.Ordinal);
			return Dict(
				("declaring_type", field.DeclaringType),
				("name", field.Name),
				("type", field.Type),
				("static", field.IsStatic),
				("access", field.Access),
				("methods", methods));
		}

		private static Dictionary<string, object> AiJson(AiStyleRecord style)
		{
			List<long> types = style.Types.ToList();
			return Dict(
				("style", style.Style),
				("name", style.Name),
				("method", style.Method),
				("file", style.File),
				("line_start", style.LineStart),
				("line_end", style.LineEnd),
				("types", types));
		}

		private static void WriteJson(string path, Dictionary<string, object> root)
		{
			byte[] utf8 = EncodeJson(root);
			File.WriteAllBytes(path, utf8);
		}

		private static byte[] EncodeJson(object value)
		{
			using MemoryStream stream = new MemoryStream();
			using (Utf8JsonWriter writer = new Utf8JsonWriter(stream, new JsonWriterOptions
			{
				Indented = true,
				SkipValidation = false,
				Encoder = JavaScriptEncoder.UnsafeRelaxedJsonEscaping
			}))
			{
				WriteNode(writer, value);
			}
			byte[] data = stream.ToArray();
			if (data.Length == 0 || data[data.Length - 1] != (byte)'\n')
			{
				byte[] withNl = new byte[data.Length + 1];
				Buffer.BlockCopy(data, 0, withNl, 0, data.Length);
				withNl[data.Length] = (byte)'\n';
				return withNl;
			}
			return data;
		}

		private static void WriteNode(Utf8JsonWriter writer, object value)
		{
			if (value == null)
			{
				writer.WriteNullValue();
				return;
			}
			Dictionary<string, object> obj = value as Dictionary<string, object>;
			if (obj != null)
			{
				writer.WriteStartObject();
				List<string> keys = obj.Keys.ToList();
				keys.Sort(StringComparer.Ordinal);
				foreach (string key in keys)
				{
					writer.WritePropertyName(key);
					WriteNode(writer, obj[key]);
				}
				writer.WriteEndObject();
				return;
			}
			List<object> list = value as List<object>;
			if (list != null)
			{
				writer.WriteStartArray();
				foreach (object item in list)
					WriteNode(writer, item);
				writer.WriteEndArray();
				return;
			}
			List<string> strings = value as List<string>;
			if (strings != null)
			{
				writer.WriteStartArray();
				foreach (string item in strings)
					writer.WriteStringValue(item);
				writer.WriteEndArray();
				return;
			}
			List<long> longs = value as List<long>;
			if (longs != null)
			{
				writer.WriteStartArray();
				foreach (long item in longs)
					writer.WriteNumberValue(item);
				writer.WriteEndArray();
				return;
			}
			string s = value as string;
			if (s != null)
			{
				writer.WriteStringValue(s);
				return;
			}
			if (value is bool)
			{
				writer.WriteBooleanValue((bool)value);
				return;
			}
			if (value is int)
			{
				writer.WriteNumberValue((int)value);
				return;
			}
			if (value is long)
			{
				writer.WriteNumberValue((long)value);
				return;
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

		private static bool IsLive(SyntaxNode node)
		{
			for (SyntaxNode current = node; current != null; current = current.Parent)
			{
				IfStatementSyntax ifStmt = current as IfStatementSyntax;
				if (ifStmt == null)
				{
					if (current is MethodDeclarationSyntax)
						break;
					continue;
				}
				bool inThen = ifStmt.Statement.Contains(node) || ifStmt.Condition.Contains(node);
				bool inElse = ifStmt.Else != null && ifStmt.Else.Contains(node);
				int eval = EvalGuard(ifStmt.Condition);
				if (inThen && eval == 0)
					return false;
				if (inElse && eval == 1)
					return false;
			}
			return true;
		}

		private static int EvalGuard(ExpressionSyntax condition)
		{
			string text = Compact(condition.ToString());
			if (text == "netMode == 2" || text == "Main.netMode == 2" || text == "netMode == 1" || text == "Main.netMode == 1")
				return 0;
			if (text == "netMode != 2" || text == "Main.netMode != 2" || text == "netMode != 1" || text == "Main.netMode != 1" || text == "netMode == 0" || text == "Main.netMode == 0")
				return 1;
			if (text == "dedServ" || text == "Main.dedServ")
				return 1;
			if (text == "!dedServ" || text == "!Main.dedServ")
				return 0;
			if (text.StartsWith("gameMenu &&", StringComparison.Ordinal) || text.StartsWith("Main.gameMenu &&", StringComparison.Ordinal))
				return 0;
			if (text == "gameMenu" || text == "Main.gameMenu")
				return 0;
			return -1;
		}

		private static string GuardText(SyntaxNode node)
		{
			List<string> parts = new List<string>();
			foreach (SyntaxNode current in node.Ancestors())
			{
				IfStatementSyntax ifStmt = current as IfStatementSyntax;
				if (ifStmt != null)
					parts.Add(Compact(ifStmt.Condition.ToString()));
				if (current is MethodDeclarationSyntax)
					break;
			}
			parts.Reverse();
			return string.Join(" && ", parts);
		}

		private static bool HasAncestorKeyword(SyntaxNode node, string keyword)
		{
			foreach (SyntaxNode current in node.Ancestors())
			{
				IfStatementSyntax ifStmt = current as IfStatementSyntax;
				if (ifStmt != null && Compact(ifStmt.Condition.ToString()).IndexOf(keyword, StringComparison.Ordinal) >= 0)
					return true;
				if (current is MethodDeclarationSyntax)
					break;
			}
			return false;
		}

		private static IEnumerable<SyntaxNode> OwnDescendants(SyntaxNode owner)
		{
			return owner.DescendantNodes(node => node == owner || !IsCallableBoundary(node));
		}

		private static bool IsCallableBoundary(SyntaxNode node)
		{
			return node is LocalFunctionStatementSyntax || node is AnonymousFunctionExpressionSyntax;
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

		private static string AssignedName(ExpressionSyntax left)
		{
			IdentifierNameSyntax ident = left as IdentifierNameSyntax;
			if (ident != null)
				return ident.Identifier.ValueText;
			MemberAccessExpressionSyntax member = left as MemberAccessExpressionSyntax;
			if (member != null)
				return member.Name.Identifier.ValueText;
			return Compact(left.ToString());
		}

		private static ExpressionSyntax StripParens(ExpressionSyntax expression)
		{
			while (expression is ParenthesizedExpressionSyntax paren)
				expression = paren.Expression;
			return expression;
		}

		private static long? LiteralLong(ExpressionSyntax expression)
		{
			if (expression == null)
				return null;
			expression = StripParens(expression);
			LiteralExpressionSyntax literal = expression as LiteralExpressionSyntax;
			if (literal != null && literal.Token.Value != null)
			{
				try
				{
					return Convert.ToInt64(literal.Token.Value, CultureInfo.InvariantCulture);
				}
				catch (Exception)
				{
					return null;
				}
			}
			PrefixUnaryExpressionSyntax unary = expression as PrefixUnaryExpressionSyntax;
			if (unary != null && unary.IsKind(SyntaxKind.UnaryMinusExpression))
			{
				long? inner = LiteralLong(unary.Operand);
				if (inner.HasValue)
					return -inner.Value;
			}
			CastExpressionSyntax cast = expression as CastExpressionSyntax;
			if (cast != null)
				return LiteralLong(cast.Expression);
			return null;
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

		private static string SimpleName(string typeName)
		{
			string simple = typeName ?? "";
			int dot = simple.LastIndexOf('.');
			if (dot >= 0)
				simple = simple.Substring(dot + 1);
			int tick = simple.IndexOf('`');
			if (tick >= 0)
				simple = simple.Substring(0, tick);
			return simple.TrimEnd('?', '[', ']');
		}

		private static string RelPath(string root, string absolute)
		{
			string rootFull = Path.GetFullPath(root);
			string absFull = Path.GetFullPath(absolute);
			if (absFull.StartsWith(rootFull, StringComparison.Ordinal) && absFull.Length > rootFull.Length)
				return absFull.Substring(rootFull.Length).TrimStart(Path.DirectorySeparatorChar, Path.AltDirectorySeparatorChar).Replace('\\', '/');
			return absFull.Replace('\\', '/');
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
			byte[] hash = SHA256.HashData(data);
			StringBuilder builder = new StringBuilder(hash.Length * 2);
			for (int i = 0; i < hash.Length; i++)
				builder.Append(hash[i].ToString("x2", CultureInfo.InvariantCulture));
			return builder.ToString();
		}

		private sealed class ProjectCompilation
		{
			internal ProjectCompilation(string projectPath, CSharpCompilation compilation, List<ParsedSource> sources)
			{
				ProjectPath = projectPath;
				Compilation = compilation;
				Sources = sources;
			}

			internal string ProjectPath;
			internal CSharpCompilation Compilation;
			internal List<ParsedSource> Sources;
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

			internal string RelativePath;
			internal byte[] Utf8;
			internal string Text;
			internal SyntaxTree Tree;
			internal string Sha256;
		}

		private sealed class MethodDecl
		{
			internal MethodDeclarationSyntax Syntax;
			internal ParsedSource Source;
			internal SemanticModel Model;
			internal string Name;
			internal string TypeName;
			internal List<string> ParameterTypes;
			internal string Key => TypeName + "." + Name + "(" + string.Join(",", ParameterTypes) + ")";
		}

		private sealed class MethodIndex
		{
			internal Dictionary<string, MethodDecl> ByKey = new Dictionary<string, MethodDecl>(StringComparer.Ordinal);
			internal Dictionary<string, List<MethodDecl>> ByTypeName = new Dictionary<string, List<MethodDecl>>(StringComparer.Ordinal);
			internal Dictionary<SyntaxTree, SemanticModel> Models = new Dictionary<SyntaxTree, SemanticModel>();
			internal Dictionary<SyntaxTree, ParsedSource> Sources = new Dictionary<SyntaxTree, ParsedSource>();

			internal MethodDecl FindByName(string typeName, string methodName)
			{
				List<MethodDecl> list;
				if (!ByTypeName.TryGetValue(typeName + "." + methodName, out list))
					return null;
				return list.Count > 0 ? list[0] : null;
			}
		}

		private sealed class CensusData
		{
			internal string PolicySha256;
			internal List<SourceRecord> Sources = new List<SourceRecord>();
			internal List<PhaseRecord> Phases = new List<PhaseRecord>();
			internal Dictionary<string, FieldRecord> Fields = new Dictionary<string, FieldRecord>(StringComparer.Ordinal);
			internal List<ClassRecord> Classifications = new List<ClassRecord>();
			internal List<RngSite> RngSites = new List<RngSite>();
			internal List<AiStyleRecord> NpcStyles = new List<AiStyleRecord>();
			internal List<AiStyleRecord> ProjectileStyles = new List<AiStyleRecord>();
			internal Dictionary<string, List<string>> UnknownTypes = new Dictionary<string, List<string>>(StringComparer.Ordinal);
		}

		private sealed class SourceRecord
		{
			internal string RelativePath;
			internal string Sha256;
			internal int Utf8Length;
		}

		private sealed class PhaseRecord
		{
			internal string Name;
			internal string Kind;
			internal string Method;
			internal string File;
			internal int LineStart;
			internal int LineEnd;
			internal string Loop;
			internal string Condition;
			internal List<PhaseRecord> Subphases;
		}

		private sealed class FieldRecord
		{
			internal string DeclaringType;
			internal string Name;
			internal string Type;
			internal bool IsStatic;
			internal bool IsEnum;
			internal string Access;
			internal HashSet<string> Methods = new HashSet<string>(StringComparer.Ordinal);
		}

		private sealed class ClassRecord
		{
			internal string DeclaringType;
			internal string Name;
			internal string Class;
			internal string Reason;
		}

		private sealed class RngSite
		{
			internal string Receiver;
			internal string Api;
			internal string Method;
			internal string File;
			internal int Line;
			internal bool GuardedByDedServ;
			internal bool GuardedByNetMode;
		}

		private sealed class AiStyleRecord
		{
			internal long Style;
			internal string Name;
			internal string Method;
			internal string File;
			internal int LineStart;
			internal int LineEnd;
			internal HashSet<long> Types = new HashSet<long>();
		}
	}
}
