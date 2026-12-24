using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;
using System.Threading;
using System.Threading.Tasks;
using Microsoft.AspNetCore.Builder;
using Microsoft.AspNetCore.Http;
using Microsoft.Extensions.Logging;

namespace RspamdWasmHost;

public static class Program
{
    private const string DefaultConfigPath = "/usr/local/etc/rspamd/rspamd.conf";
    private const string DefaultListen = "http://127.0.0.1:11333";

    private sealed class Options
    {
        public string Mode = "serve";
        public string? Wasm;
        public string? Runtime;
        public string ConfigPath = DefaultConfigPath;
        public string Listen = DefaultListen;
        public string From = "";
        public string Rcpt = "";
        public string Helo = "";
        public string Ip = "";
        public string Hostname = "";
        public string QueueId = "";
    }

    private static void PrintUsage()
    {
        Console.Error.WriteLine("""
            RspamdWasmHost - Wasmtime host for the Rspamd wasm32-wasip1 scanner

            Usage:
              RspamdWasmHost [serve] [options]       HTTP /checkv2 server (default)
              RspamdWasmHost scan [options] < msg.eml > result.json
              RspamdWasmHost --version | --help

            Options:
              --wasm PATH       Path to rspamd-wasi-scan.wasm (env RSPAMD_WASM)
              --runtime DIR     Path to staged runtime tree preopened as guest /
                                (env RSPAMD_WASM_RUNTIME; default: ./runtime)
              --config PATH     Guest path of config file
                                (default: /usr/local/etc/rspamd/rspamd.conf)
              --listen URL      Server URL (default: http://127.0.0.1:11333)
              --from VALUE      Envelope From (scan mode)
              --rcpt VALUE      Envelope Rcpt (scan mode)
              --helo VALUE      HELO value (scan mode)
              --ip VALUE        Client IP (scan mode)
              --hostname VALUE  Hostname (scan mode)
              --queue-id VALUE  Queue-Id (scan mode)
            """);
    }

    private static string? FindAsset(string name)
    {
        var candidates = new[]
        {
            Path.Combine(Directory.GetCurrentDirectory(), name),
            Path.Combine(AppContext.BaseDirectory, name),
            Path.Combine(AppContext.BaseDirectory, "assets", name),
        };
        return candidates.FirstOrDefault(File.Exists);
    }

    private static Options ParseOptions(string[] argv)
    {
        var o = new Options();
        var list = new List<string>(argv);
        if (list.Count > 0 && !list[0].StartsWith("-", StringComparison.Ordinal))
        {
            o.Mode = list[0].ToLowerInvariant();
            list.RemoveAt(0);
        }

        for (int i = 0; i < list.Count; i++)
        {
            string a = list[i];
            string Next() => i + 1 < list.Count ? list[++i] : throw new ArgumentException($"Missing value for {a}");
            switch (a)
            {
                case "--wasm": o.Wasm = Next(); break;
                case "--runtime": o.Runtime = Next(); break;
                case "--config": o.ConfigPath = Next(); break;
                case "--listen": o.Listen = Next(); break;
                case "--from": o.From = Next(); break;
                case "--rcpt": o.Rcpt = Next(); break;
                case "--helo": o.Helo = Next(); break;
                case "--ip": o.Ip = Next(); break;
                case "--hostname": o.Hostname = Next(); break;
                case "--queue-id": o.QueueId = Next(); break;
                default: throw new ArgumentException($"Unknown option: {a}");
            }
        }

        if (o.Mode != "serve" && o.Mode != "scan")
            throw new ArgumentException($"Unknown command: {o.Mode}");
        return o;
    }

    public static async Task<int> Main(string[] args)
    {
        if (args.Any(a => a is "--help" or "-h"))
        {
            PrintUsage();
            return 0;
        }
        if (args.Any(a => a is "--version" or "-V"))
        {
            Console.WriteLine("RspamdWasmHost 1.0.0 (Wasmtime 48)");
            return 0;
        }

        Options opts;
        try
        {
            opts = ParseOptions(args);
        }
        catch (Exception ex)
        {
            Console.Error.WriteLine("rspamd-wasm-host: " + ex.Message);
            PrintUsage();
            return 2;
        }

        try
        {
            string wasmPath = opts.Wasm
                              ?? Environment.GetEnvironmentVariable("RSPAMD_WASM")
                              ?? FindAsset("rspamd-wasi-scan.wasm")
                              ?? throw new FileNotFoundException(
                                  "rspamd-wasi-scan.wasm not found; pass --wasm or set RSPAMD_WASM");
            string runtimeDir = opts.Runtime
                                ?? Environment.GetEnvironmentVariable("RSPAMD_WASM_RUNTIME")
                                ?? FindDirectory("runtime")
                                ?? throw new DirectoryNotFoundException(
                                    "runtime directory not found; pass --runtime or set RSPAMD_WASM_RUNTIME");

            using var scanner = new WasmRspamdScanner(wasmPath, runtimeDir, opts.ConfigPath);

            if (opts.Mode == "scan")
                return await RunScanAsync(scanner, opts);
            return await RunServerAsync(scanner, opts);
        }
        catch (Exception ex)
        {
            Console.Error.WriteLine("rspamd-wasm-host: " + ex.Message);
            return 1;
        }
    }

    private static string? FindDirectory(string name)
    {
        var candidates = new[]
        {
            Path.Combine(Directory.GetCurrentDirectory(), name),
            Path.Combine(AppContext.BaseDirectory, name),
        };
        return candidates.FirstOrDefault(Directory.Exists);
    }

    private static async Task<int> RunScanAsync(WasmRspamdScanner scanner, Options opts)
    {
        using var ms = new MemoryStream();
        await Console.OpenStandardInput().CopyToAsync(ms);
        var req = new ScanRequest
        {
            Data = ms.ToArray(),
            From = opts.From,
            Rcpt = opts.Rcpt,
            Helo = opts.Helo,
            Ip = opts.Ip,
            Hostname = opts.Hostname,
            QueueId = opts.QueueId,
        };
        string json = await scanner.ScanAsync(req);
        Console.Out.WriteLine(json);
        return 0;
    }

    private static async Task<int> RunServerAsync(WasmRspamdScanner scanner, Options opts)
    {
        var builder = WebApplication.CreateSlimBuilder();
        builder.Logging.ClearProviders();
        builder.Logging.AddSimpleConsole(o => { o.SingleLine = true; o.TimestampFormat = "HH:mm:ss "; });
        builder.Logging.SetMinimumLevel(LogLevel.Warning);
        builder.WebHost.UseUrls(opts.Listen);
        var app = builder.Build();

        app.MapGet("/", () => Results.Json(new
        {
            service = "rspamd-wasm-host",
            wasm = "wasm32-wasip1",
            runtime = "wasmtime",
            endpoints = new[] { "/checkv2", "/ping", "/healthy" },
        }));

        app.MapGet("/ping", () => Results.Json(new { success = true }));
        app.MapGet("/healthy", () => Results.Json(new { success = true }));

        app.MapPost("/checkv2", async (HttpContext ctx) =>
        {
            try
            {
                using var ms = new MemoryStream();
                await ctx.Request.Body.CopyToAsync(ms, ctx.RequestAborted);
                var req = new ScanRequest
                {
                    Data = ms.ToArray(),
                    From = ctx.Request.Headers["From"].ToString(),
                    Rcpt = ctx.Request.Headers["Rcpt"].ToString(),
                    Helo = ctx.Request.Headers["Helo"].ToString(),
                    Ip = ctx.Request.Headers["Ip"].ToString(),
                    Hostname = ctx.Request.Headers["Hostname"].ToString(),
                    QueueId = ctx.Request.Headers["Queue-Id"].ToString(),
                };

                string json = await scanner.ScanAsync(req, ctx.RequestAborted);
                ctx.Response.StatusCode = StatusCodes.Status200OK;
                ctx.Response.ContentType = "application/json";
                await ctx.Response.WriteAsync(json, ctx.RequestAborted);
            }
            catch (OperationCanceledException)
            {
                ctx.Response.StatusCode = 499;
            }
            catch (Exception ex)
            {
                ctx.Response.StatusCode = StatusCodes.Status500InternalServerError;
                await ctx.Response.WriteAsJsonAsync(new { error = ex.Message });
            }
        });

        Console.WriteLine($"RspamdWasmHost listening on {opts.Listen} (config={opts.ConfigPath})");
        await app.RunAsync();
        return 0;
    }
}
