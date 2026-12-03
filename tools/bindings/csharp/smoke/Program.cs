// Drives the real nopeui.dll through the generated C# bindings.
//
// The point is not coverage but contact: a generated wrapper is only proven
// when a foreign language compiles it and calls the exports the shared library
// actually ships.
using System.Runtime.InteropServices;
using NopeUI;

namespace NopeUI.Smoke;

internal static class Program
{
    private const int Ok = 0;

    [DllImport("nopeui", CallingConvention = CallingConvention.Cdecl)]
    private static extern int nopeui_init(IntPtr desc);

    [DllImport("nopeui", CallingConvention = CallingConvention.Cdecl)]
    private static extern void nopeui_shutdown();

    [DllImport("nopeui", CallingConvention = CallingConvention.Cdecl)]
    private static extern int nopeui_node_create(NopeUIStr type, out IntPtr node);

    [DllImport("nopeui", CallingConvention = CallingConvention.Cdecl)]
    private static extern void nopeui_node_release(IntPtr node);

    [DllImport("nopeui", CallingConvention = CallingConvention.Cdecl)]
    private static extern int nopeui_node_get_str(IntPtr node, NopeUIStr name, out NopeUIStr value);

    [DllImport("nopeui", CallingConvention = CallingConvention.Cdecl)]
    private static extern int nopeui_node_get_number(IntPtr node, NopeUIStr name, out double value);

    private static void Check(bool condition, string what)
    {
        if (!condition)
        {
            Console.Error.WriteLine($"check failed: {what}");
            Environment.Exit(1);
        }
    }

    private static string Text(NopeUIStr value)
    {
        return Marshal.PtrToStringUni(value.Data, checked((int)(uint)value.Size)) ?? string.Empty;
    }

    private static int Main()
    {
        Check(nopeui_init(IntPtr.Zero) == Ok, "init");

        NopeUIStr type = NopeUIStr.From("button");
        Check(nopeui_node_create(type, out IntPtr node) == Ok, "create a button");
        NopeUIStr.Free(ref type);
        Check(node != IntPtr.Zero, "node handle");

        var props = new ButtonProps { Node = node };

        Check(props.SetText("Save") == Ok, "set Text");
        Check(props.SetWidth(120.0) == Ok, "set Width");
        Check(props.SetIsEnabled(true) == Ok, "set IsEnabled");

        NopeUIStr textName = NopeUIStr.From("Text");
        Check(nopeui_node_get_str(node, textName, out NopeUIStr text) == Ok, "get Text");
        Check(Text(text) == "Save", "Text round trip");
        NopeUIStr.Free(ref textName);

        NopeUIStr widthName = NopeUIStr.From("Width");
        Check(nopeui_node_get_number(node, widthName, out double width) == Ok, "get Width");
        Check(Math.Abs(width - 120.0) < 0.5, "Width round trip");
        NopeUIStr.Free(ref widthName);

        nopeui_node_release(node);
        nopeui_shutdown();
        Console.WriteLine("csharp smoke ok");
        return 0;
    }
}
