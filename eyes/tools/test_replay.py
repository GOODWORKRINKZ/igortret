"""Сет через плату: перевод снимка, разбор ответа и подсчёт. Плату и снимки тест не трогает."""

import replay


def test_colours_go_with_the_high_byte_first():
    assert replay.rgb565(bytes((255, 0, 0, 0, 255, 0, 0, 0, 255, 8, 4, 8))) == bytes((0xF8, 0, 0x07, 0xE0, 0, 0x1F, 0x08, 0x21))


class _Port:
    def __init__(self, *lines):
        self.lines = list(lines)

    def readline(self):
        return self.lines.pop(0) if self.lines else b""


def test_the_board_is_heard_through_the_noise_of_its_loader():
    ticks = iter(range(100))
    assert replay.wait_ready(_Port(b"\xf8\x00\x7e\xff", b"\x1c\x80\xe0REPLAY READY\r\n"), clock=lambda: next(ticks))
    assert not replay.wait_ready(_Port(b"\x00REPLAY NO PSRAM\r\n"), clock=lambda: next(ticks))
    assert not replay.wait_ready(_Port(b"Eyes: valid frames; UART link active.\r\n"), clock=lambda: next(ticks))


def test_an_answer_of_the_board_is_understood():
    said = replay.answer_of("R 7 0.40 21 60 2 0.93 0.99,10,20,50,70 0.31,0,0,9,9")
    assert said == {"scale": 0.4, "ms": 81, "boxes": [(0.99, 10, 20, 50, 70), (0.31, 0, 0, 9, 9)]}
    assert replay.answer_of("R 0 0.20 7 0 0 0.00")["boxes"] == []


def test_found_missed_and_extra_are_counted():
    face = [10, 20, 40, 50]
    on_the_face, elsewhere, unsure = (0.9, 12, 22, 50, 70), (0.9, 200, 100, 240, 150), (0.4, 10, 20, 50, 70)
    answers = {
        "found.jpg": [{"scale": 0.4, "ms": 80, "boxes": [on_the_face]}],
        "missed.jpg": [{"scale": 0.4, "ms": 90, "boxes": [unsure]}],
        "wrong.jpg": [{"scale": 0.4, "ms": 100, "boxes": [elsewhere]}],
        "empty.jpg": [{"scale": 0.4, "ms": 20, "boxes": [elsewhere]}],
    }
    labels = {"found.jpg": face, "missed.jpg": face, "wrong.jpg": face, "empty.jpg": None}
    assert replay.compare(answers, labels) == [{"scale": 0.4, "found": 1, "there": 3, "extra": 2, "ms": 90}]
