"""Confere cinco conexoes GATT e 50 ecos consecutivos do BT62Check."""
import argparse
import asyncio

from bleak import BleakClient, BleakScanner

SERVICE = "b3a667a2-fdac-5298-8c13-89c980f2d1f1"
MESSAGE = "b3a667a2-fdac-5298-8c13-89c980f2d1f2"


async def check(address):
    def matches(device, data):
        return (device.address.upper() == address.upper() and data.local_name == "Celer-BT62Check"
                and SERVICE in data.service_uuids)

    for cycle in range(5):
        # Cada conexao depende de um novo anuncio do servico, inclusive
        # quando a malha alterna os anuncios no mesmo endereco.
        device = await BleakScanner.find_device_by_filter(matches, timeout=35 if not cycle else 10)
        if device is None:
            raise TimeoutError(f"Sem anuncio do Celer Link no ciclo {cycle + 1}")
        replies = asyncio.Queue()
        async with BleakClient(device, timeout=10) as client:
            await client.start_notify(MESSAGE, lambda _, data: replies.put_nowait(bytes(data)))
            for i in range(10):
                payload = f"check{10 * cycle + i}".encode()
                await client.write_gatt_char(MESSAGE, payload, response=True)
                if await asyncio.wait_for(replies.get(), 3) != b"ok" + payload:
                    raise RuntimeError(f"Eco incorreto para {payload!r}")
                await asyncio.sleep(0.11)
        print(f"Ciclo {cycle + 1}/5: 10 ecos conferidos", flush=True)
        await asyncio.sleep(1.3)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("address", help="Endereco BLE da placa de teste")
    asyncio.run(asyncio.wait_for(check(parser.parse_args().address), 130))
