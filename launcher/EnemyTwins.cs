using System;
using System.Collections.Generic;
using System.IO;
using System.Text.RegularExpressions;

// Rebuild the maps and event scripts that contain every enemy twice; tools/Build-EnemyTwins.py makes the recipes.
public static class EnemyTwins
{
    const int Maps = 18, Scripts = 17;
    public static void Add(string game, string recipes, Dictionary<string, byte[]> files)
    {
        int maps = 0, scripts = 0;
        foreach (string recipe in Directory.GetFiles(recipes, "*.xml")) {
            Match name = Regex.Match(Path.GetFileName(recipe), @"^(m1\d_0\d_00_0\d)\.(msb|emevd)\.xml$");
            if (!name.Success) throw new InvalidDataException("Enemy twins: unexpected recipe " + Path.GetFileName(recipe) + ".");
            bool map = name.Groups[2].Value == "msb";
            string target = map ? "map\\MapStudio\\" + name.Groups[1].Value + ".msb" : "event\\" + name.Groups[1].Value + ".emevd.dcx";
            files[target] = HellAssets.Reconstruct(game, recipe, files);
            if (map) maps++; else scripts++;
        }
        // Copies without their event scripts would break boss fights.
        if (maps != Maps || scripts != Scripts) throw new InvalidDataException("Enemy twins: recipes are missing.");
    }
}
