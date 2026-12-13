# Ghidra MCP Bridge - HTTP Query Access

## Endpoint distinction

There are two different local HTTP interfaces:

- `http://127.0.0.1:8080/` is the GhidraMCP plugin's REST backend. It is
  started inside Ghidra GUI when the extension is enabled and a program is
  open.
- `http://127.0.0.1:8081/mcp` is `ghidra-mcp`'s MCP Streamable HTTP endpoint.
  It speaks MCP JSON-RPC, not REST; for example, `GET /segments` is not a
  valid query on port 8081.

The bridge is installed with pipx (`ghidra-mcp` 2.0.0). The earlier note that
the server was already running was stale: neither port had a listener. The
installed GhidraMCP extension targets Ghidra 12.1.4, while the existing Ghidra
11.1.2 installation lacks PyGhidra. PyGhidra is installed in the bridge's pipx
environment. Use Ghidra 12.1.4 and Java 21 for headless mode.

Verified: the headless service is running on loopback port 8081, and an MCP
`get_program_info` query returned `usbwr.exe` with 629 functions.

## Start headless MCP for usbwr.exe

Install the official Ghidra 12.1.4 release, then run this from the repository
root. It imports/analyzes the mounted executable in a separate temporary
project; it does not modify the existing Ghidra project or the mounted binary.

```bash
JAVA_HOME="$HOME/.local/opt/weatherlife-java21/usr/lib/jvm/java-21-openjdk-amd64" \
PATH="$HOME/.local/opt/weatherlife-java21/usr/lib/jvm/java-21-openjdk-amd64/bin:$PATH" \
ghidra-mcp \
  --headless \
  --binary "/run/media/rjmonna/92C22B75C22B5D2B/Program Files (x86)/Weather/usbwr.exe" \
  --project /tmp/weatherlife-mcp-usbwr \
  --project-name usbwr \
  --ghidra-install-dir "$HOME/.local/opt/ghidra-12.1.4/ghidra_12.1.4_PUBLIC" \
  --extension-jar "$HOME/.config/ghidra/ghidra_11.1.2_PUBLIC/Extensions/GhidraMCP/lib/GhidraMCP.jar" \
  --transport streamable-http \
  --mcp-host 127.0.0.1 \
  --mcp-port 8081 \
  --ready-timeout 240 \
  --discard
```

Keep the process running while querying. It binds MCP to loopback at
`http://127.0.0.1:8081/mcp`; Ghidra's internal REST backend uses a separate
ephemeral local port in headless mode.

## Make a query

Use an MCP client instead of a plain HTTP GET to `/mcp`. This example uses the
Python environment where the bridge is installed:

```bash
"$HOME/.local/share/pipx/venvs/ghidra-mcp/bin/python" - <<'PY'
import asyncio
from mcp import ClientSession
from mcp.client.streamable_http import streamablehttp_client

async def main():
    async with streamablehttp_client("http://127.0.0.1:8081/mcp") as (read, write, _):
        async with ClientSession(read, write) as session:
            await session.initialize()
            result = await session.call_tool("get_program_info", arguments={})
            print(result)

asyncio.run(main())
PY
```

Available tools include `list_segments`, `list_strings`,
`get_function_by_address`, `decompile_function_by_address`, and
`disassemble_function`.

## Direct REST queries in GUI mode

To use the REST paths directly, start Ghidra GUI with GhidraMCP enabled, open
the target program, then query port 8080:

```bash
curl --fail 'http://127.0.0.1:8080/health'
curl --fail 'http://127.0.0.1:8080/segments?offset=0&limit=20'
curl --fail 'http://127.0.0.1:8080/strings?filter=CITY_AND_WMO&limit=20'
```

These are not the MCP server endpoint. If port 8080 is closed, the Ghidra GUI
plugin is not running or did not load. If port 8081 is closed, start the
`ghidra-mcp` command above.

## Existing static finding

In the mounted `usbwr.exe`, `CITY_AND_WMO` is at virtual address `0x00447838`;
the instruction at `0x00412b4f` references it. Confirm the active binary using
`get_program_info` before querying those addresses. The current request-type,
selector, and display-confidence findings are in
[docs/REVERSE_ENGINEERING.md](./docs/REVERSE_ENGINEERING.md) and
[docs/PROTOCOL.md](./docs/PROTOCOL.md).
