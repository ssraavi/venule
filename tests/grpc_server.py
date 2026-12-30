"""A gRPC server with reflection for the tests, on port 8768.

It needs `grpcio-tools` and `grpcio-reflection`, and builds its code from
`hello.proto` when it starts.
"""

import sys
import tempfile
from concurrent import futures
from pathlib import Path

import grpc
from grpc_reflection.v1alpha import reflection
from grpc_tools import protoc

HERE = Path(__file__).parent
PORT = 8768


def build():
    """Compiles the schema and returns its two modules."""
    out = tempfile.mkdtemp()
    known = Path(protoc.__file__).parent / "_proto"
    protoc.main(
        ["", f"-I{HERE}", f"-I{known}", f"--python_out={out}"]
        + [f"--grpc_python_out={out}", "hello.proto"]
    )
    sys.path.insert(0, out)
    import hello_pb2
    import hello_pb2_grpc

    return hello_pb2, hello_pb2_grpc


def main():
    """Runs the server until stopped."""
    messages, services = build()

    class Shop(services.ShopServicer):
        """Answers with what it was sent."""

        def Echo(self, request, context):
            """Adds the caller's token to the name."""
            meta = dict(context.invocation_metadata())
            request.item_name += meta.get("authorization", "")
            return request

        def Many(self, request, context):
            """Sends the item three times."""
            for number in range(3):
                request.id = number
                yield request

        def Join(self, request_iterator, context):
            """Joins the names of every item."""
            names = [item.item_name for item in request_iterator]
            return messages.Item(item_name="+".join(names))

        def Fail(self, request, context):
            """Always fails."""
            context.abort(grpc.StatusCode.NOT_FOUND, "no such item")

        def Chat(self, request_iterator, context):
            """Answers each item as soon as it comes, and counts them."""
            for number, item in enumerate(request_iterator, 1):
                yield messages.Item(item_name=item.item_name + "!", id=number)

    server = grpc.server(futures.ThreadPoolExecutor(max_workers=4))
    services.add_ShopServicer_to_server(Shop(), server)
    names = (
        messages.DESCRIPTOR.services_by_name["Shop"].full_name,
        reflection.SERVICE_NAME,
    )
    reflection.enable_server_reflection(names, server)
    server.add_insecure_port(f"127.0.0.1:{PORT}")
    server.start()
    server.wait_for_termination()


if __name__ == "__main__":
    main()
