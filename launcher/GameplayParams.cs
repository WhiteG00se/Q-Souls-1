using System;
using System.Collections.Generic;
using System.IO;
using System.Text;

// Healing miracle range and blocking stats. Offsets come from the game's own paramdefs.
public static class GameplayParams
{
    const float HealRadius = 40, SunlightRadius = 60;
    const int SoothingSunlight = 3100, BountifulSunlight = 3200, BulletSize = 160;
    // Magic row, its self-only effect, and the unused bullet IDs that will replace it.
    static readonly int[][] Heals = { new[]{5000,1400,3110}, new[]{5010,1420,3120}, new[]{5020,1410,3130} };
    // Every heal has a base row followed by four miracle-resonance levels.
    const int Levels = 5;

    sealed class Table
    {
        public int Entry, Start, Size;
        public readonly List<int> Ids = new List<int>(); // file order, which is not always sorted
        public readonly Dictionary<int, int> Rows = new Dictionary<int, int>();
        public int this[int id]
        {
            get { Require(Rows.ContainsKey(id), "Missing parameter row " + id + "."); return Rows[id]; }
        }
    }
    static void Require(bool condition, string message)
    {
        if (!condition) throw new InvalidDataException(message);
    }
    static int Int32(byte[] data, int offset)
    {
        Require(offset >= 0 && offset <= data.Length - 4, "Invalid parameter bounds.");
        return BitConverter.ToInt32(data, offset);
    }
    static void Write(byte[] data, int offset, byte[] value) { Buffer.BlockCopy(value, 0, data, offset, value.Length); }
    static void Write(byte[] data, int offset, int value) { Write(data, offset, BitConverter.GetBytes(value)); }
    static void Write(byte[] data, int offset, float value) { Write(data, offset, BitConverter.GetBytes(value)); }

    static string Text(byte[] data, int offset)
    {
        int end = Array.IndexOf(data, (byte)0, offset);
        Require(end >= 0, "Unterminated parameter text.");
        return Encoding.ASCII.GetString(data, offset, end - offset);
    }
    // StartingClasses.Patch has already validated the DSR binder header.
    static Table Open(byte[] data, string name, int rowSize)
    {
        Table table = null;
        for (int i = 0; i < Int32(data, 16); i++)
        {
            int entry = 32 + 24 * i;
            if (!Text(data, Int32(data, entry + 16)).EndsWith("\\" + name + ".param", StringComparison.Ordinal)) continue;
            Require(table == null, "Duplicate parameter file.");
            table = new Table { Entry = entry, Start = Int32(data, entry + 8), Size = Int32(data, entry + 4) };
        }
        Require(table != null && table.Start > 0 && table.Size >= 48 && table.Start <= data.Length - table.Size &&
            Int32(data, table.Entry + 20) == table.Size && (Int32(data, table.Start + 44) & 0xffffff) == 0x200, "Unsupported parameter file: " + name);
        int count = BitConverter.ToUInt16(data, table.Start + 10), first = 48 + count * 12;
        for (int i = 0; i < count; i++)
        {
            int row = table.Start + 48 + 12 * i, offset = Int32(data, row + 4);
            Require(offset == first + i * rowSize && offset <= table.Size - rowSize, "Unsupported parameter row: " + name);
            int id = Int32(data, row);
            Require(!table.Rows.ContainsKey(id), "Duplicate parameter row " + id + ".");
            table.Ids.Add(id);
            table.Rows.Add(id, table.Start + offset);
        }
        return table;
    }
    // Clone Soothing Sunlight, which heals the caster and allies with the same effect.
    static byte[] AddHealBullets(byte[] data)
    {
        Table bullets = Open(data, "Bullet", BulletSize);
        var added = new SortedDictionary<int, int>();
        foreach (int[] heal in Heals)
            for (int level = 0; level < Levels; level++) added.Add(heal[2] + level, heal[1] + level);
        int template = bullets[SoothingSunlight], tableGrowth = 12 * added.Count, dataGrowth = BulletSize * added.Count;
        int firstRow = 48 + 12 * bullets.Ids.Count, rowsEnd = firstRow + BulletSize * bullets.Ids.Count;
        Require(Int32(data, bullets.Start) >= rowsEnd, "Unsupported bullet text layout.");

        var ids = new List<int>(bullets.Ids);
        int nameOffset = Int32(data, bullets.Start + 48 + 12 * ids.IndexOf(SoothingSunlight) + 8);
        byte[] file = new byte[bullets.Size + tableGrowth + dataGrowth];
        Buffer.BlockCopy(data, bullets.Start, file, 0, 48);
        Write(file, 0, Int32(file, 0) + tableGrowth + dataGrowth);
        Write(file, 4, BitConverter.GetBytes(checked((ushort)(BitConverter.ToUInt16(file, 4) + tableGrowth))));
        Write(file, 10, BitConverter.GetBytes(checked((ushort)(bullets.Ids.Count + added.Count))));

        foreach (int id in added.Keys) Require(!bullets.Rows.ContainsKey(id), "Heal bullet ID is already used.");
        // Keep the game's row order; the new IDs belong right after Soothing Sunlight's last level.
        ids.InsertRange(ids.IndexOf(SoothingSunlight + Levels - 1) + 1, added.Keys);
        for (int i = 0, old = 0; i < ids.Count; i++)
        {
            int entry = 48 + 12 * i, row = firstRow + tableGrowth + BulletSize * i, effect;
            bool isNew = added.TryGetValue(ids[i], out effect);
            int name = isNew ? nameOffset : Int32(data, bullets.Start + 48 + 12 * old++ + 8);
            Buffer.BlockCopy(data, isNew ? template : bullets[ids[i]], file, row, BulletSize);
            Write(file, entry, ids[i]);
            Write(file, entry + 4, row);
            Write(file, entry + 8, name == 0 ? 0 : name + tableGrowth + dataGrowth);
            if (!isNew) continue;
            Write(file, row + 96, effect);  // spEffectIDForShooter
            Write(file, row + 108, effect); // spEffectId0
            Write(file, row + 72, HealRadius);
        }
        Buffer.BlockCopy(data, bullets.Start + rowsEnd, file, rowsEnd + tableGrowth + dataGrowth, bullets.Size - rowsEnd);

        // Append the larger file so every other binder entry keeps its offset.
        int start = (data.Length + 15) & ~15;
        byte[] result = new byte[start + file.Length];
        Buffer.BlockCopy(data, 0, result, 0, data.Length);
        Buffer.BlockCopy(file, 0, result, start, file.Length);
        Write(result, bullets.Entry + 4, file.Length);
        Write(result, bullets.Entry + 8, start);
        Write(result, bullets.Entry + 20, file.Length);
        return result;
    }
    static void PatchHealing(byte[] data)
    {
        Table bullets = Open(data, "Bullet", BulletSize), magic = Open(data, "Magic", 48), effects = Open(data, "SpEffectParam", 368);
        for (int level = 0; level < Levels; level++)
        {
            Write(data, bullets[SoothingSunlight + level] + 72, SunlightRadius); // hitRadiusMax
            Write(data, bullets[BountifulSunlight + level] + 72, SunlightRadius);
        }
        foreach (int[] heal in Heals)
        {
            int row = magic[heal[0]];
            Require(BitConverter.ToInt16(data, row + 10) == heal[1] && data[row + 35] == 2, "Unsupported healing miracle.");
            Write(data, row + 10, BitConverter.GetBytes((short)heal[2])); // refId
            data[row + 35] = 1; // refCategory: bullet
            // These self-heals also accept enemies. Match Soothing Sunlight's targets instead.
            for (int level = 0; level < Levels; level++)
                data[effects[heal[1] + level] + 349] &= 0xfb; // effectTargetEnemy
        }
    }
    // Block classes 1 to 4. A fully upgraded item gains 10%: 55, 66, 77 and 88 stability.
    static readonly short[] Stability = { 50, 60, 70, 80 };
    static readonly float[] PhysicalBlock = { 70, 85, 88, 91 };
    const float MaximumUpgrade = 0.1f;

    static int BlockClass(int id, byte motion, byte guardMotion)
    {
        switch (motion) // wepmotionCategory
        {
            case 41: case 43: return 1; // Catalysts, talismans, pyromancy flames, Skull Lantern, whips
            case 20: case 23: case 28: case 29: case 30: // Daggers, straight and curved swords, katanas, axes
                return 2;
            case 25: case 27: case 33: case 42: // (Curved) greatswords, thrusting swords, hammers, fists
                return 3;
            case 26: case 32: case 35: case 36: case 47: return 4; // Ultra greatswords, greataxes, great hammers, spears, greatshields
            case 38: // Halberds, except Scythe, Great Scythe and Lifehunt Scythe
                id /= 1000;
                return id == 1107 || id == 1150 || id == 1151 ? 3 : 4;
            case 48: return guardMotion == 2 ? 2 : 3; // 2 is the small-shield guard stance.
            default: throw new InvalidDataException("Unsupported weapon category " + motion + ".");
        }
    }
    // Upgrade paths branch off at +5 or +10, so continue from that level instead of losing stability.
    static float PathStart(int type)
    {
        if (type >= 1000 && type < 2000) return 0; // Unique, dragon and demon equipment has a single path.
        switch (type / 100 % 10)
        {
            case 0: return 0;
            case 3: case 4: case 6: case 8: return 5 / 15f; // Raw, Magic, Divine, Fire
            default: return 10 / 15f; // Crystal, Lightning, Enchanted, Occult, Chaos
        }
    }
    static void PatchBlocking(byte[] data)
    {
        var types = new HashSet<int>();
        foreach (KeyValuePair<int, int> weapon in Open(data, "EquipParamWeapon", 272).Rows)
        {
            int row = weapon.Value;
            // Zero means that the equipment cannot block, such as bows and ammunition.
            if (BitConverter.ToSingle(data, row + 48) <= 0) continue;
            int index = BlockClass(weapon.Key, data[row + 227], data[row + 228]) - 1;
            Write(data, row + 48, PhysicalBlock[index]);
            Write(data, row + 212, BitConverter.GetBytes(Stability[index])); // staminaGuardDef
            types.Add(BitConverter.ToInt16(data, row + 214)); // reinforceTypeId
        }
        Table upgrades = Open(data, "ReinforceParamWeapon", 88);
        foreach (int type in types)
        {
            int maximum = 0;
            while (upgrades.Rows.ContainsKey(type + maximum + 1)) maximum++;
            Require(maximum == 5 || maximum == 10 || maximum == 15, "Unsupported upgrade path " + type + ".");
            float start = PathStart(type);
            for (int level = 0; level <= maximum; level++)
                Write(data, upgrades[type + level] + 76, 1 + MaximumUpgrade * (start + (1 - start) * level / maximum));
        }
    }
    static void PatchShopPrices(byte[] data)
    {
        // Indexed by the shop's equipType, with the matching sellValue offsets.
        Table[] items = { Open(data, "EquipParamWeapon", 272), Open(data, "EquipParamProtector", 232),
            Open(data, "EquipParamAccessory", 64), Open(data, "EquipParamGoods", 92) };
        int[] sellValues = { 28, 28, 20, 16 };
        foreach (KeyValuePair<int, int> shop in Open(data, "ShopLineupParam", 32).Rows)
        {
            int row = shop.Value, price = Int32(data, row + 4);
            if (price <= 0) continue; // The attunement menu, not a real shop.
            price = Math.Max(1, (price + 5) / 10);
            Write(data, row + 4, price);
            // Items sold more than 10 times must not resell at a profit. Row 1 is an unused placeholder.
            int quantity = BitConverter.ToInt16(data, row + 20), type = data[row + 23];
            if (shop.Key == 1 || (quantity >= 0 && quantity <= 10)) continue;
            int sell = items[type][Int32(data, row)] + sellValues[type];
            Write(data, sell, Math.Min(Int32(data, sell), price));
        }
    }
    public static byte[] Patch(byte[] source)
    {
        byte[] data = AddHealBullets(StartingClasses.Unpack(source));
        PatchHealing(data);
        PatchBlocking(data);
        PatchShopPrices(data);
        return StartingClasses.Pack(source, data);
    }
}
