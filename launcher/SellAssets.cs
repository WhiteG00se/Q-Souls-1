using System;
using System.Collections.Generic;

// Bonfire rows for the native sell menu and for selling all duplicates at once.
public static partial class RespecAssets
{
    public const int SellTextId = 15000994, SellDuplicatesTextId = 15000995, SellConfirmTextId = 15000996;
    public const int SellMenuIndex = 15, SellDuplicatesMenuIndex = 16;
    public const int SellDuplicatesRequest = -2, SellPreviewRequest = -3; // Must match runtime/SellDuplicates.h; the native scripts pass -1.
    const int OpenDialog = 17, CloseDialog = 18, OpenSellShop = 46, ReverseHollowingText = 10010732;

    static void PatchSellBonfires(Esd esd)
    {
        foreach (var states in esd.Groups.Values) {
            var menus = new List<State>(); State native = null;
            foreach (var state in states.Values) foreach (var c in state.Enter) {
                if (c.Bank != 1) continue;
                if (c.Id == 19 && Integer(c.Args[1]) == TextId) menus.Add(state);
                if (c.Id == OpenDialog && Integer(c.Args[1]) == ReverseHollowingText) native = state;
            }
            foreach (var menu in menus) {
                foreach (var c in menu.Enter) if (c.Bank == 1 && c.Id == 19)
                    Need(Integer(c.Args[0]) != SellMenuIndex && Integer(c.Args[0]) != SellDuplicatesMenuIndex, "Bonfire sell menu index collision.");
                Need(states.ContainsKey(20) && native != null && native.Conditions.Count == 5, "Native bonfire submenu states missing.");
                long id = 0; foreach (long key in states.Keys) if (key >= id) id = key + 1;

                var sell = new State { Id = id };
                sell.Enter.Add(new Command(OpenSellShop, -1, -1));
                foreach (var c in states[20].Conditions) if (c.Target != menu.Id) sell.Conditions.Add(CopyQualityCondition(c));
                sell.Conditions.Add(new Condition(menu.Id, new byte[] { 0x59, 0x82, 64, 0, 0, 0, 0x85, 0x40, 0x95, 0xa1 })); // Menu 64 closed.

                // Native yes/no dialog: two interruptions, closed, yes, no.
                var confirm = new State { Id = id + 1 };
                confirm.Enter.Add(new Command(OpenSellShop, SellPreviewRequest, SellPreviewRequest));
                confirm.Enter.Add(new Command(OpenDialog, 8, SellConfirmTextId, 3, 4, 2));
                foreach (var c in native.Conditions) confirm.Conditions.Add(CopyQualityCondition(c));
                confirm.Conditions[2].Target = confirm.Conditions[4].Target = id + 3;
                confirm.Conditions[3].Target = id + 2;
                var accept = CloseSellDialog(id + 2, menu.Id);
                accept.Enter.Add(new Command(OpenSellShop, SellDuplicatesRequest, SellDuplicatesRequest));
                var cancel = CloseSellDialog(id + 3, menu.Id);

                menu.Enter.Add(new Command(19, SellMenuIndex, SellTextId, -1));
                menu.Enter.Add(new Command(19, SellDuplicatesMenuIndex, SellDuplicatesTextId, -1));
                menu.Conditions.Add(QualitySelection(sell.Id, SellMenuIndex));
                menu.Conditions.Add(QualitySelection(confirm.Id, SellDuplicatesMenuIndex));
                foreach (var state in new[] { sell, confirm, accept, cancel }) states.Add(state.Id, state);
            }
        }
    }
    static State CloseSellDialog(long id, long menu)
    {
        var state = new State { Id = id }; // Same cleanup as the native bonfire dialogs.
        foreach (int command in new[] { 36, 35, CloseDialog }) state.Enter.Add(new Command(command));
        state.Conditions.Add(new Condition(menu, Number(1)));
        return state;
    }
    public static string SellText(string language, int textId, string catalog = null)
    {
        return Localized(language, 3 + textId - SellTextId, catalog).Replace("\\n", "\n");
    }
    static byte[] SellTexts(byte[] bytes, string language, string catalog)
    {
        for (int id = SellTextId; id <= SellConfirmTextId; id++) bytes = PatchFmg(bytes, SellText(language, id, catalog), id);
        return bytes;
    }
}
