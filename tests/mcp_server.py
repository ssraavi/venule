"""A small MCP server over HTTP for trying the MCP method by hand."""

import json
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

PORT = 8769
SESSION = "session-1"
TOOLS = [
    {
        "name": "weather",
        "description": "The weather in a city.",
        "inputSchema": {
            "type": "object",
            "properties": {
                "city": {"type": "string"},
                "days": {"type": "integer", "default": 2},
                "unit": {"enum": ["C", "F"]},
            },
            "required": ["city", "days"],
        },
    },
    {"name": "fail", "inputSchema": {"type": "object"}},
]


class Handler(BaseHTTPRequestHandler):
    """Answers calls as JSON, and calls of tools as an event stream."""

    protocol_version = "HTTP/1.1"

    def log_message(self, *args):
        """Stays quiet."""

    def reply(self, status, body=b"", kind="application/json"):
        """Writes a whole reply.

        Args:
            status: The HTTP status.
            body: The bytes of the body.
            kind: The type of the body.
        """
        self.send_response(status)
        self.send_header("Content-Type", kind)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Mcp-Session-Id", SESSION)
        self.end_headers()
        self.wfile.write(body)

    def do_POST(self):
        """Answers one message."""
        size = int(self.headers.get("Content-Length") or 0)
        asked = json.loads(self.rfile.read(size))
        method = asked["method"]
        if method != "initialize":
            if self.headers.get("Mcp-Session-Id") != SESSION:
                self.reply(400)
                return
        if "id" not in asked:
            self.reply(202)
            return
        params = asked.get("params", {})
        out = {"jsonrpc": "2.0", "id": asked["id"]}
        if method == "initialize":
            out["result"] = {
                "protocolVersion": "2025-06-18",
                "capabilities": {"tools": {}},
                "serverInfo": {"name": "test", "version": "1"},
            }
        elif method == "tools/list":
            # One tool on each page.
            at = int(params.get("cursor", 0))
            out["result"] = {"tools": TOOLS[at : at + 1]}
            if at + 1 < len(TOOLS):
                out["result"]["nextCursor"] = str(at + 1)
        elif params["name"] == "weather":
            days = [
                {"day": i + 1, "sky": {"clouds": 10 * i, "rain": False}}
                for i in range(params["arguments"]["days"])
            ]
            text = f"Sunny in {params['arguments']['city']}"
            out["result"] = {
                "content": [{"type": "text", "text": text}],
                "structuredContent": {"days": days},
            }
        else:
            out["error"] = {"code": -32602, "message": "It always fails"}
        note = {"jsonrpc": "2.0", "method": "notifications/message"}
        if method == "tools/call":
            text = "".join(
                f"event: message\ndata: {json.dumps(one)}\n\n"
                for one in (note, out)
            )
            self.reply(200, text.encode(), "text/event-stream")
        else:
            self.reply(200, json.dumps(out).encode())


if __name__ == "__main__":
    ThreadingHTTPServer(("127.0.0.1", PORT), Handler).serve_forever()
