"""Кино на рамке без рамки: кадры ловит сокет на этом же компьютере."""

import socket
import struct

import pytest

import play


@pytest.fixture()
def wall():
    """Порт вместо рамки и отправитель, который шлёт в него."""
    door = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    door.bind(("127.0.0.1", 0))
    door.settimeout(2)
    frame = play.Frame("127.0.0.1", door.getsockname()[1])
    yield door, frame
    frame.close()
    door.close()


def packet(door):
    raw = door.recv(2048)
    flags, number, kind, whom, offset, length = struct.unpack(">BBBBIH", raw[:10])
    assert len(raw) == 10 + length <= 1472  # помещается в один пакет домашней сети
    assert (flags & ~play.PUSH, kind, whom) == (0x40, 0x0B, 1)
    return bool(flags & play.PUSH), number, offset, raw[10:]


def test_a_frame_is_nine_packets_and_only_the_last_is_marked(wall):
    door, frame = wall
    sent = bytes((index * 7 + index // 251) % 256 for index in range(play.FRAME_BYTES))
    frame.show(sent)
    parts = [packet(door) for _ in range(9)]
    assert [last for last, *_ in parts] == [False] * 8 + [True]
    assert [number for _, number, *_ in parts] == list(range(1, 10))
    got = bytearray(play.FRAME_BYTES)
    for _, _, offset, pixels in parts:
        got[offset:offset + len(pixels)] = pixels
    assert bytes(got) == sent


def test_numbers_go_round_without_zero(wall):
    door, frame = wall
    numbers = []
    for _ in range(4):
        frame.show(bytes(play.FRAME_BYTES))
        numbers += [packet(door)[1] for _ in range(9)]
    assert numbers == [index % 15 + 1 for index in range(36)]


def test_goodbye_is_a_marked_packet_without_pixels(wall):
    door, frame = wall
    frame.goodbye()
    last, _, _, pixels = packet(door)
    assert last and pixels == b""


def test_a_frame_of_another_size_is_not_sent(wall):
    _, frame = wall
    with pytest.raises(ValueError):
        frame.show(bytes(32 * 32 * 3))


class Clock:
    """Часы, которые идут, только когда ждут или когда рамка «думает»."""

    def __init__(self, thinking):
        self.now, self.thinking, self.shown_at = 100.0, list(thinking), []

    def show(self, _pixels):
        self.shown_at.append(round(self.now - 100.0, 3))
        self.now += self.thinking.pop(0) if self.thinking else 0.0

    def pause(self, seconds):
        self.now += seconds


def test_frames_go_by_the_clock_and_do_not_catch_up():
    clock = Clock(thinking=[0.01, 0.02, 1.0, 0.0])
    shown = play.play(clock, [b""] * 6, fps=20, clock=lambda: clock.now, pause=clock.pause)
    assert shown == 6
    assert clock.shown_at == [0.0, 0.05, 0.1, 1.1, 1.15, 1.2]


def test_waves_are_frames_of_the_wall():
    pictures = list(play.waves(0.2, 10))
    assert len(pictures) == 2 and {len(pixels) for pixels in pictures} == {play.FRAME_BYTES}
    assert max(pictures[0]) <= 110 and pictures[0] != pictures[1]
