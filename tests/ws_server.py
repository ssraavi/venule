"""WebSocket servers for the tests: plain on 8766, and with TLS on 8767."""

import asyncio
import ssl
import subprocess
import tempfile
from pathlib import Path

from websockets.asyncio.server import serve


async def echo(connection):
    """Sends back every message."""
    async for message in connection:
        await connection.send(f"echo {message}")


async def main():
    """Runs both servers until stopped."""
    folder = Path(tempfile.mkdtemp())
    subprocess.run(
        ["openssl", "req", "-x509", "-newkey", "rsa:2048", "-nodes"]
        + ["-keyout", folder / "key.pem", "-out", folder / "cert.pem"]
        + ["-days", "2", "-subj", "/CN=localhost"],
        check=True,
        capture_output=True,
    )
    context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    context.load_cert_chain(folder / "cert.pem", folder / "key.pem")
    async with serve(echo, "127.0.0.1", 8766):
        async with serve(echo, "127.0.0.1", 8767, ssl=context):
            await asyncio.Future()


if __name__ == "__main__":
    asyncio.run(main())
