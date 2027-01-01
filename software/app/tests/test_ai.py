#!/usr/bin/env python3
"""The AI interface from outside, against the simulated card: keys and headers, both generations of MCP, the user's questions, every tool.
usage: test_ai.py FOLDER_WITH_atxovp_AND_busranger-ai [PICTURE.png]      (about 1 minute; with the package "mcp" also its client)"""
import base64, http.client, json, os, subprocess, sys, tempfile, threading, time

BIN, PORT = os.path.abspath(sys.argv[1]), 8397
tmp = tempfile.mkdtemp(prefix="busranger-ai-test-")
env = {k: v for k, v in os.environ.items() if not k.startswith("ATXOVP_")}
#      n  power on refused     f power on + box    y reset    t type (10 min)   y..: see below
ANSWERS = "nfytyyyyny-"
env.update(HOME=tmp, XDG_CONFIG_HOME=tmp + "/cfg", QT_QPA_PLATFORM=env.get("QT_QPA_PLATFORM", "offscreen"), ATXOVP_TEST_AI=f"{PORT}:{ANSWERS}", ATXOVP_TEST_AI_DIR=tmp + "/ai")
if len(sys.argv) > 2: env["ATXOVP_TEST_AI_SHOT"] = os.path.abspath(sys.argv[2])
bad = 0


def check(what, ok, info=""):
    global bad
    bad += not ok
    print("ok  " if ok else "FAIL", what, "" if ok else f"  {str(info)[:600]}", flush=True)


def http_(method, path, body=None, key="test-key", **h):
    c = http.client.HTTPConnection("127.0.0.1", PORT, timeout=130)
    head = {"Authorization": "Bearer " + key, "Content-Type": "application/json", **{k.replace("_", "-"): v for k, v in h.items()}}
    c.request(method, path, body if isinstance(body, (str, bytes, type(None))) else json.dumps(body), head)
    r = c.getresponse()
    d = r.read()
    try: d = json.loads(d)
    except ValueError: pass
    return r.status, d


def tool(which, /, **a):
    return http_("POST", "/tool/" + which, a, X_AI_Name="Test AI")[1]


log = open(tmp + "/app.log", "w+")
app = subprocess.Popen([BIN + "/atxovp"], env=env, stdout=log, stderr=subprocess.STDOUT)
try:
    for _ in range(80):
        time.sleep(0.1)
        try: http_("GET", "/tools"); break
        except OSError: pass
    time.sleep(1.5)
    # ---- the door
    check("no key: 401", http_("GET", "/tools", key="x" * 8)[0] == 401 and http_("POST", "/mcp", {}, key="")[0] == 401)
    check("web pages stay out: 403", http_("GET", "/tools", Origin="http://127.0.0.1:%d" % PORT)[0] == 403 and http_("GET", "/tools", Host="evil.example")[0] == 403)
    if os.path.exists("/proc/net/tcp"):
        l = [x.split()[1] for x in open("/proc/net/tcp").readlines()[1:] if x.split()[3] == "0A" and x.split()[1].endswith(":%04X" % PORT)]
        check("only on this computer", l == ["0100007F:%04X" % PORT], l)
    check("nonsense is refused", http_("POST", "/mcp", "{")[0] == 400 and http_("GET", "/mcp")[0] == 405 and http_("POST", "/tool/nope", {})[0] == 404 and http_("POST", "/tool/get_status", "[1]")[0] == 400
          and http_("POST", "/mcp", None, Content_Length="99999999")[0] == 413)
    check("arguments are checked", all(not tool(n, **a)["ok"] for n, a in [("power", {}), ("power", {"action": "explode"}), ("get_status", {"x": 1}), ("wait_for", {}), ("wait_for", {"timeout_s": 999, "post_code": "00"}),
          ("type_text", {"text": "caf\u00e9"}), ("press_key", {"key": "hyper"})]))
    n = len(http_("GET", "/tools")[1]["tools"])
    check("the description", b"How far to trust it" in http_("GET", "/describe")[1] and "How far" in tool("describe_card")["text"])
    # ---- MCP, both generations by hand
    s, d = http_("POST", "/mcp", {"jsonrpc": "2.0", "id": 1, "method": "initialize", "params": {"protocolVersion": "2025-06-18", "capabilities": {}, "clientInfo": {"name": "old", "version": "1"}}})
    check("MCP before 2026: initialize", s == 200 and d["result"]["protocolVersion"] == "2025-06-18" and "resultType" not in d["result"], d)
    check("MCP: notification 202", http_("POST", "/mcp", {"jsonrpc": "2.0", "method": "notifications/initialized"})[0] == 202)
    meta = {"io.modelcontextprotocol/protocolVersion": "2026-07-28", "io.modelcontextprotocol/clientCapabilities": {}, "io.modelcontextprotocol/clientInfo": {"name": "new"}}
    H = dict(MCP_Protocol_Version="2026-07-28")
    s, d = http_("POST", "/mcp", {"jsonrpc": "2.0", "id": 2, "method": "server/discover", "params": {"_meta": meta}}, Mcp_Method="server/discover", **H)
    check("MCP 2026: discover", s == 200 and d["result"]["supportedVersions"][0] == "2026-07-28" and d["result"]["resultType"] == "complete", d)
    s, d = http_("POST", "/mcp", {"jsonrpc": "2.0", "id": 3, "method": "tools/call", "params": {"name": "get_status", "arguments": {}, "_meta": meta}}, Mcp_Method="tools/call", Mcp_Name="get_status", **H)
    check("MCP 2026: a call", s == 200 and json.loads(d["result"]["content"][0]["text"])["simulated"] is True and d["result"]["isError"] is False, d)
    s, d = http_("POST", "/mcp", {"jsonrpc": "2.0", "id": 4, "method": "tools/call", "params": {"name": "emergency_stop", "arguments": {}, "_meta": meta}}, Mcp_Method="tools/call", Mcp_Name="get_status", **H)
    check("MCP 2026: header and body differ", s == 400 and d["error"]["code"] == -32020, d)
    s, d = http_("POST", "/mcp", {"jsonrpc": "2.0", "id": 5, "method": "x", "params": {"_meta": {**meta, "io.modelcontextprotocol/protocolVersion": "2099-01-01"}}}, MCP_Protocol_Version="2099-01-01")
    check("MCP: unknown version", s == 400 and d["error"]["code"] == -32022 and "2026-07-28" in d["error"]["data"]["supported"], d)
    # ---- the user's questions
    st = tool("get_status")
    check("status, PC off", st["simulated"] and st["sense_board"] and st["power_state"] == "off" and len(st["voltages"]) == 6 and st["you_may"]["power_on"] == "asks the user", st)
    r = tool("power", action="on")
    check("power on: the user says no", not r["ok"] and "said no" in r["error"] and tool("get_status")["power_state"] == "off", r)
    r = tool("power", action="on")
    check("power on: yes, with the box ticked", r["ok"] and r["power_state"] == "running", r)
    check("the box shows in the status", "more minutes" in tool("get_status")["you_may"]["power_on"])
    r = tool("wait_for", post_code="2A", timeout_s=20)
    check("wait for a POST code", r["ok"] and r["happened"], r)
    r = tool("wait_for", screen_text="A:\\>", at_end=True, timeout_s=40)
    check("wait for the prompt", r["happened"] and "SIMULATED PC" in r["screen"], r)
    p = tool("get_post_log")["starts"][-1]["codes"]
    check("POST log with meanings", len(p) == 41 and all(c["meaning"] for c in p) and "ms_to_next" not in p[-1] and p[0]["ms_to_next"] > 0, p[:2])
    st = tool("get_status")
    check("status, PC running", st["last_post_code"]["code"] == "00" and st["bus"]["clock_mhz"] > 1 and any(v["pc_side_v"] > 11 for v in st["voltages"]), st)
    r = tool("read_screen", picture=True)
    png = base64.b64decode(r["picture_png_base64"])
    check("screen as text and picture", "SIMULATED" in r["text"] and png[:4] == b"\x89PNG" and len(png) > 3000)
    check("serial port and events", "heard_on_the_bus" in tool("read_serial") and any("E-STOP" not in e for e in tool("get_events")["events"]))
    r = tool("wait_for", screen_text="never there", timeout_s=1)
    check("a wait that ends without it", r["ok"] and not r["happened"] and r["waited_s"] < 2, r)
    runs = len(tool("get_post_log", starts=8)["starts"])
    r = tool("reset_pc")
    t = tool("get_post_log", starts=8)["starts"]
    check("reset (asked)", r["ok"] and len(t) == runs + 1, r)
    r = tool("type_text", text="dir\n")
    check("typing (asked): the simulated module took it", r["ok"] and r["keys_sent"] == 4, r)
    r = tool("press_key", key="f1")
    check("a key within the 10 minutes: no question", r["ok"], r)
    r = tool("press_key", key="delete", ctrl=True, alt=True)
    check("Ctrl+Alt+Del is a reset, so it asks", r["ok"], r)
    # ---- disks
    r = tool("make_disk", drive="A", name="job", files=[{"name": "HELLO.TXT", "text": "Hello\nold PC\n"}, {"name": "DATA.BIN", "base64": base64.b64encode(bytes(range(256))).decode()}])
    check("make a floppy and put it in (asked)", r["ok"] and r["image"] == "job.img" and r["state"] in ("ready", "comes when the test PC is switched on"), r)
    d = tool("list_disks", drive="A")
    check("its files", [f["file"] for f in d["A"]["files"]] == ["HELLO.TXT", "DATA.BIN"], d)
    check("read them back", tool("read_disk_file", drive="A", name="hello.txt")["text"] == "Hello\r\nold PC\r\n" and base64.b64decode(tool("read_disk_file", drive="A", name="DATA.BIN")["base64"]) == bytes(range(256)))
    r = tool("make_disk", drive="B", name="job", copy_of="A", files=[{"name": "NEW.TXT", "text": "x"}])
    check("a copy with one more file, never over the old one (asked)", r["ok"] and r["image"] == "job (2).img" and len(tool("list_disks", drive="B")["B"]["files"]) == 3 and len(tool("list_disks", drive="A")["A"]["files"]) == 2, r)
    for _ in range(3):
        r = tool("write_disk_file", drive="B", name="hello.txt", text="changed")
        if r["ok"] or "right now" not in r["error"]: break
        time.sleep(2.5)
    check("write a file to it (asked)", r["ok"] and tool("read_disk_file", drive="B", name="HELLO.TXT")["text"] == "changed", r)
    open(tmp + "/secret.img", "wb").write(bytes(1474560))
    os.symlink(tmp + "/secret.img", tmp + "/ai/link.img")
    check("files outside the AI folder stay out of reach", all(not tool("insert_disk", drive="A", image=i)["ok"] for i in ("../secret.img", tmp + "/secret.img", "link.img", "", ".")))
    check("bad names are refused without a question", all(not tool("make_disk", drive="A", name=n, files=f)["ok"] for n, f in [("../x", []), ("x", [{"name": "..", "text": ""}]), ("x", [{"name": "CON", "text": ""}]), ("x", [{"name": "A/B", "text": ""}]), ("NUL", [])]))
    # ---- stop
    r = tool("emergency_stop")
    st = tool("get_status")
    check("E-STOP needs no question and ends every allowance", r["ok"] and st["power_state"] in ("off", "tripped") and set(st["you_may"].values()) == {"asks the user"}, (r, st["you_may"]))
    r = tool("power", action="on")
    check("after the stop it asks again (no)", not r["ok"] and "said no" in r["error"], r)
    r = tool("power", action="safe_first")
    check("safe first start (asked)", r["ok"], r)
    # ---- whoever asked is gone: the question goes too. And a second question while one is open.
    t0 = time.time()
    c = http.client.HTTPConnection("127.0.0.1", PORT)
    c.request("POST", "/tool/power", json.dumps({"action": "off"}), {"Authorization": "Bearer test-key"})
    time.sleep(0.5)
    r = tool("reset_pc")
    check("one question at a time", not r["ok"] and "Another question" in r["error"], r)
    c.close(); time.sleep(0.3)
    # ---- the console program and stdio
    e2 = dict(env, BUSRANGER_URL=f"http://127.0.0.1:{PORT}", BUSRANGER_KEY="test-key")
    cli = lambda *a, **k: subprocess.run([BIN + "/busranger-ai", *a], env=e2, capture_output=True, text=True, timeout=60, **k)
    r = cli("wait_for", "power_state=running", "timeout_s=10")
    check("command line", r.returncode == 0 and json.loads(r.stdout)["happened"], r)
    r = cli("read_screen", "picture=true", "--save", tmp + "/s.png")
    check("command line: picture into a file", r.returncode == 0 and open(tmp + "/s.png", "rb").read(4) == b"\x89PNG" and "picture_png" not in r.stdout, r.stdout[:200])
    check("command line: help and wrong calls", "emergency_stop" in cli("tools").stdout and cli("power", "action=boom").returncode == 2 and cli("get_status", '{"a":').returncode == 2)
    r = cli("mcp", input='{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-11-25","capabilities":{},"clientInfo":{"name":"stdio"}}}\n{"jsonrpc":"2.0","method":"notifications/initialized"}\n'
            '{"jsonrpc":"2.0","id":"a","method":"tools/list"}\nnonsense\n{"jsonrpc":"2.0","id":7,"method":"tools/call","params":{"name":"get_status","arguments":{}}}\n')
    o = [json.loads(x) for x in r.stdout.splitlines()]
    check("stdio", len(o) == 4 and len(o[1]["result"]["tools"]) == n and o[2]["error"]["code"] == -32700 and '"simulated":true' in o[3]["result"]["content"][0]["text"], r.stdout[:300])
    r = subprocess.run([BIN + "/busranger-ai", "get_status"], env=dict(e2, BUSRANGER_URL="http://127.0.0.1:1"), capture_output=True, text=True)
    check("app closed: a clear answer", r.returncode == 1 and "does not answer" in r.stdout, r)
    # ---- the official client, if it is here
    try:
        import asyncio, httpx2
        from mcp import Client, StdioServerParameters
        from mcp.client.stdio import stdio_client
        from mcp.client.streamable_http import streamable_http_client
    except ImportError as x:
        print("--   official MCP client not tested:", x)
    else:
        async def official():
            async def use(t, mode, name):
                async with Client(t, mode=mode) as c:
                    l = await c.list_tools()
                    r = await c.call_tool("read_screen", {"picture": True})
                    k = await c.read_resource("busranger://card")
                    check(f"official MCP client, {name}", len(l.tools) == n and [x.type for x in r.content] == ["text", "image"] and "BUSRANGER" in k.contents[0].text)
            for mode in ("auto", "legacy"):
                async with httpx2.AsyncClient(headers={"Authorization": "Bearer test-key"}, trust_env=False) as hc:
                    await use(streamable_http_client(f"http://127.0.0.1:{PORT}/mcp", http_client=hc), mode, "HTTP " + mode)
                await use(stdio_client(StdioServerParameters(command=BIN + "/busranger-ai", args=["mcp"], env=e2)), mode, "stdio " + mode)
        try: asyncio.run(official())
        except BaseException as x:
            import traceback; traceback.print_exc(); check("official MCP client", False, repr(x))
    log.flush(); log.seek(0)
    q = [l for l in log.read().splitlines() if l.startswith("QUESTION")]
    check("each question reached the user, no more", len(q) == len(ANSWERS), q)
    print("\n".join(q))
    check("the app is still running", app.poll() is None)
finally:
    app.kill()
print("AI test:", "FAIL" if bad else "ok")
sys.exit(bool(bad))
