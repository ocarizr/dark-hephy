// Loaded by RoslynCodeTaskFactory on both MSBuild hosts.
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text.RegularExpressions;
using Microsoft.Build.Framework;
using Microsoft.Build.Utilities;

public sealed class PrepareIncludeViews : Task
{
    [Required] public string Checkout { get; set; }
    [Required] public string ViewBase { get; set; }
    [Required] public string ViewKey { get; set; }
    [Required] public string Host { get; set; }
    [Required] public ITaskItem[] Targets { get; set; }
    public ITaskItem[] Headers { get; set; }
    public ITaskItem[] Edges { get; set; }
    public ITaskItem[] TestHeaders { get; set; }
    public ITaskItem[] PrivateAccess { get; set; }
    public string Entry { get; set; }
    public bool PublicOnly { get; set; }
    [Output] public ITaskItem[] Views { get; set; }

    private static readonly Regex ProjectName = new Regex(@"^[a-z][a-z0-9_]*$");
    private static readonly Regex HeaderKey = new Regex(@"^(?:[a-z][a-z0-9_]*/)+[a-z][a-z0-9_]*\.hpp$");
    private readonly Dictionary<string, Dictionary<string, FileSystemInfo>> directoryEntries =
        new Dictionary<string, Dictionary<string, FileSystemInfo>>(StringComparer.Ordinal);

    public override bool Execute()
    {
        try
        {
            Checkout = Path.GetFullPath(Checkout);
            string[] targets = Targets.Where(Applies).Select(item => item.ItemSpec).ToArray();
            if (targets.Any(name => !ProjectName.IsMatch(name)) ||
                targets.Distinct(StringComparer.OrdinalIgnoreCase).Count() != targets.Length ||
                (!String.IsNullOrEmpty(Entry) && !targets.Contains(Entry, StringComparer.Ordinal)))
            {
                throw new InvalidOperationException("Invalid, duplicate or unavailable native include target.");
            }

            var activeTargets = new HashSet<string>(targets, StringComparer.Ordinal);
            var publicHeaders = (Headers ?? Array.Empty<ITaskItem>()).Where(item =>
                Applies(item) && item.GetMetadata("Public") == "true" &&
                activeTargets.Contains(item.GetMetadata("Owner")));
            var exports = new List<KeyValuePair<string, string>>();
            var contractKeys = new HashSet<string>(StringComparer.Ordinal);
            foreach (ITaskItem item in publicHeaders)
            {
                var export = PublicExport(item);
                exports.Add(export);
                if (item.GetMetadata("Contract") == "true" || item.GetMetadata("ContractDependency") == "true")
                {
                    contractKeys.Add(export.Key);
                }
            }

            var testExports = (TestHeaders ?? Array.Empty<ITaskItem>()).Where(Applies)
                .Select(item => TestExport(item, targets)).ToArray();
            CheckUnique(exports.Concat(testExports.Select(test => test.Item2)));
            var edges = (Edges ?? Array.Empty<ITaskItem>()).Where(item =>
                Applies(item) && activeTargets.Contains(item.GetMetadata("Owner")))
                .ToLookup(item => item.GetMetadata("Owner"), StringComparer.Ordinal);
            Views = targets.Where(name => String.IsNullOrEmpty(Entry) || name == Entry)
                .Select(name => Prepare(name, exports, edges, testExports, contractKeys)).ToArray();
            return true;
        }
        catch (Exception error) when (error is IOException || error is InvalidOperationException ||
                                      error is ArgumentException || error is UnauthorizedAccessException)
        {
            Log.LogError(error.Message);
            return false;
        }
    }

    private bool Applies(ITaskItem item)
    {
        string host = item.GetMetadata("Host");
        return host == "" || host == Host || (host == "posix" && Host != "windows-x64");
    }

    private KeyValuePair<string, string> PublicExport(ITaskItem item)
    {
        string owner = item.GetMetadata("Owner");
        string prefix = "../src/" + owner + "/public/";
        string path = item.ItemSpec.Replace('\\', '/');
        if (!path.StartsWith(prefix, StringComparison.Ordinal))
        {
            throw new InvalidOperationException("Public header outside its physical owner: " + path);
        }

        return Export(owner + "/" + path.Substring(prefix.Length), path);
    }

    private Tuple<string[], KeyValuePair<string, string>, string> TestExport(ITaskItem item, string[] targets)
    {
        string path = item.GetMetadata("Header").Replace('\\', '/');
        string[] consumers = item.GetMetadata("Consumers").Split(',');
        var declared = (Headers ?? Array.Empty<ITaskItem>()).SingleOrDefault(header =>
            Applies(header) && header.ItemSpec.Replace('\\', '/') == path &&
            header.GetMetadata("Public") != "true");
        if (!item.ItemSpec.StartsWith("test_support/", StringComparison.Ordinal) ||
            !path.StartsWith("../tests/", StringComparison.Ordinal) || declared == null ||
            consumers.Distinct(StringComparer.Ordinal).Count() != consumers.Length ||
            consumers.Except(targets, StringComparer.Ordinal).Any())
        {
            throw new InvalidOperationException("Invalid native test support registration: " + item.ItemSpec);
        }

        return Tuple.Create(consumers, Export(item.ItemSpec, path), declared.GetMetadata("Owner"));
    }

    private KeyValuePair<string, string> Export(string key, string declaredPath)
    {
        if (!HeaderKey.IsMatch(key) ||
            !Regex.IsMatch(declaredPath, @"^\.\./(?:src|tests)/(?:[a-z][a-z0-9_]*/)+[a-z][a-z0-9_]*\.hpp$"))
        {
            throw new InvalidOperationException("Invalid native include mapping: " + key + " -> " + declaredPath);
        }

        string actual = ExactCheckoutPath(declaredPath.Substring(3));
        if (!File.Exists(actual))
        {
            throw new InvalidOperationException("Expected a native header file: " + declaredPath);
        }

        return new KeyValuePair<string, string>(key, actual);
    }

    private string ExactCheckoutPath(string relativePath)
    {
        string current = Checkout;
        foreach (string component in relativePath.Split('/'))
        {
            if (!directoryEntries.TryGetValue(current, out var entries))
            {
                entries = new DirectoryInfo(current).EnumerateFileSystemInfos()
                    .ToDictionary(entry => entry.Name, StringComparer.Ordinal);
                directoryEntries.Add(current, entries);
            }

            if (!entries.TryGetValue(component, out var entry) || (entry.Attributes & FileAttributes.ReparsePoint) != 0)
            {
                throw new InvalidOperationException("Missing, wrong-case or redirected native path: " + relativePath);
            }

            current = entry.FullName;
        }

        return current;
    }

    private static void CheckUnique(IEnumerable<KeyValuePair<string, string>> exports)
    {
        var keys = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        var files = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        foreach (var export in exports)
        {
            if (!keys.Add(export.Key) || !files.Add(export.Value))
            {
                throw new InvalidOperationException("Duplicate native include key or file: " + export.Key);
            }
        }
    }

    private Dictionary<string, bool> EligibleOwners(
        string entry, ILookup<string, ITaskItem> edges, HashSet<string> owners, IEnumerable<string> fixtures)
    {
        var visible = new Dictionary<string, bool>(StringComparer.Ordinal) { [entry] = true };
        var direct = PublicOnly ? edges[entry].Where(PublicEdge) : edges[entry];
        var queue = new Queue<ITaskItem>(direct.Concat(fixtures.SelectMany(fixture =>
            edges[fixture].Where(PublicEdge))));
        while (queue.Count != 0)
        {
            ITaskItem edge = queue.Dequeue();
            string owner = edge.ItemSpec;
            string scope = edge.GetMetadata("Scope");
            if (!owners.Contains(owner) || (scope != "" && scope != "contracts"))
            {
                throw new InvalidOperationException("Invalid native include edge: " + edge.GetMetadata("Owner") + " -> " + owner);
            }

            bool all = scope == "";
            if (visible.TryGetValue(owner, out bool previous) && (previous || !all))
            {
                continue;
            }

            visible[owner] = all;
            string role = all ? "Public" : "ContractPublic";
            foreach (var next in edges[owner].Where(item => item.GetMetadata(role) == "true"))
            {
                queue.Enqueue(next);
            }
        }

        return visible;
    }

    private static bool PublicEdge(ITaskItem item)
    {
        return item.GetMetadata("Public") == "true";
    }

    private static bool Eligible(string key, Dictionary<string, bool> owners, HashSet<string> contracts)
    {
        int separator = key.IndexOf('/');
        return owners.TryGetValue(key.Substring(0, separator), out bool all) &&
            (all || contracts.Contains(key) || key.Substring(separator + 1).StartsWith("contracts/", StringComparison.Ordinal));
    }

    private ITaskItem Prepare(string entry, IReadOnlyList<KeyValuePair<string, string>> exports,
        ILookup<string, ITaskItem> edges, Tuple<string[], KeyValuePair<string, string>, string>[] testExports,
        HashSet<string> contracts)
    {
        var producers = new HashSet<string>(exports.Select(export => export.Key.Split('/')[0]), StringComparer.Ordinal);
        var fixtures = testExports.Where(test => !PublicOnly && test.Item1.Contains(entry)).ToArray();
        var visible = EligibleOwners(entry, edges, producers, fixtures.Select(test => test.Item3));
        var selected = exports.Where(export => Eligible(export.Key, visible, contracts))
            .Concat(fixtures.Select(test => test.Item2));
        string root = Path.GetFullPath(Path.Combine(ViewBase, entry, PublicOnly ? ViewKey + ".public" : ViewKey));
        Publish(root, selected.ToDictionary(export => export.Key, export => Forwarder(root, export), StringComparer.Ordinal));

        var view = new TaskItem(entry);
        view.SetMetadata("Path", root);
        var ownPrivate = new[] { "src/" + entry + "/private", "tests/" + entry + "/private" }
            .Where(path => Directory.Exists(Path.Combine(Checkout, path)));
        var registered = (PrivateAccess ?? Array.Empty<ITaskItem>())
            .Where(item => Applies(item) && item.GetMetadata("Owner") == entry)
            .Select(item => item.ItemSpec);
        view.SetMetadata("PrivateDirectories", String.Join(";", ownPrivate.Concat(registered).Select(ExactCheckoutPath)));
        return view;
    }

    private static string Forwarder(string root, KeyValuePair<string, string> export)
    {
        string directory = Path.GetDirectoryName(Path.Combine(root, export.Key));
        var from = new Uri(directory + Path.DirectorySeparatorChar);
        string relative = Uri.UnescapeDataString(from.MakeRelativeUri(new Uri(export.Value)).ToString());
        if (relative.IndexOfAny(new[] { '"', '\r', '\n', '\\', ':' }) >= 0 || !relative.StartsWith("../", StringComparison.Ordinal))
        {
            throw new InvalidOperationException("Cannot emit a relative native include for " + export.Key);
        }

        return "// Generated by MSBuild. Edit the tracked header.\n#include \"" + relative + "\"\n";
    }

    private static void Publish(string root, Dictionary<string, string> files)
    {
        if (!Directory.Exists(root))
        {
            Directory.CreateDirectory(Path.GetDirectoryName(root));
            string staging = root + "." + Guid.NewGuid().ToString("N");
            try
            {
                Directory.CreateDirectory(staging);
                foreach (var file in files)
                {
                    string path = Path.Combine(staging, file.Key);
                    Directory.CreateDirectory(Path.GetDirectoryName(path));
                    File.WriteAllText(path, file.Value);
                }

                try { Directory.Move(staging, root); }
                catch (IOException) when (Directory.Exists(root)) { }
            }
            finally
            {
                if (Directory.Exists(staging))
                {
                    Directory.Delete(staging, recursive: true);
                }
            }
        }

        VerifyTree(root, root, files);
    }

    private static int VerifyEntries(string root, string directory, Dictionary<string, string> files)
    {
        int count = 0;
        if ((File.GetAttributes(directory) & FileAttributes.ReparsePoint) != 0)
        {
            throw new InvalidOperationException("Redirected native include view: " + directory);
        }

        foreach (string path in Directory.EnumerateFileSystemEntries(directory))
        {
            var attributes = File.GetAttributes(path);
            if ((attributes & FileAttributes.Directory) != 0)
            {
                count += VerifyEntries(root, path, files);
                continue;
            }

            string key = path.Substring(root.Length + 1).Replace('\\', '/');
            if ((attributes & FileAttributes.ReparsePoint) != 0 ||
                !files.TryGetValue(key, out string expected) || File.ReadAllText(path) != expected)
            {
                throw new InvalidOperationException("Unexpected native include forwarder; clean before rebuilding: " + path);
            }

            count++;
        }

        return count;
    }

    private static void VerifyTree(string root, string directory, Dictionary<string, string> files)
    {
        if (VerifyEntries(root, directory, files) != files.Count)
        {
            throw new InvalidOperationException("Incomplete native include view; clean before rebuilding: " + root);
        }
    }
}
