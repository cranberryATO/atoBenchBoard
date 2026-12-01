"""Interpreter: modes, help, parameter checks, menus, line editor."""

import pytest

EXPECTED_COMMANDS = {
    "help", "mode", "ps", "test so", "uart1 stats", "adc read", "adc list",
    "dac set", "dac list", "dac gen", "dac acq", "gpio show", "gpio set",
    "pwm",
}


def test_mode_json(cli):
    assert cli.command("mode json") == {"mode": "json", "ok": True}


def test_help_lists_the_commands(cli):
    commands = cli.command("help")["commands"]
    names = {c["command"] for c in commands}
    assert EXPECTED_COMMANDS <= names
    for c in commands:
        assert c["usage"].startswith(c["command"])
        assert c["help"]


def test_help_filters_on_a_word(cli):
    names = {c["command"] for c in cli.command("help dac")["commands"]}
    assert names == {"dac set", "dac list", "dac gen", "dac acq"}


def test_help_unknown_word(cli):
    reply = cli.request("help nothing")
    assert reply["ok"] is False
    assert "no command" in reply["error"]


def test_unknown_command(cli):
    reply = cli.request("nothing")
    assert reply["ok"] is False
    assert "unknown command" in reply["error"]


@pytest.mark.parametrize("line, error", [
    ("dac set", "usage: dac set <n> <ch> <mv>"),
    ("dac set 1 1", "usage: dac set <n> <ch> <mv>"),
    ("dac set 1 1 1000 1", "usage: dac set <n> <ch> <mv>"),
    ("dac set 0 1 1000", "<n>: out of range 1..4"),
    ("dac set 1 1 4000", "<mv>: out of range 0..3300"),
    ("dac set 1 1 10x", "<mv>: invalid number '10x'"),
    ("dac gen triangle 100 1000", "<shape>: expected sine|square|saw"),
    ("mode xml", "<mode>: expected plain|json"),
])
def test_parameter_errors(cli, line, error):
    reply = cli.request(line)
    assert reply == {"error": error, "ok": False}


@pytest.mark.parametrize("line", ["dac set 1 1 20k", "dac set 1 1 0x10000"])
def test_number_formats_are_parsed(cli, line):
    # k suffix and hexadecimal are numbers: the error is the range
    assert "out of range" in cli.request(line)["error"]


def test_number_formats_in_range(cli):
    assert cli.command("dac gen sine 100 0x3e8")["vpp"] == 1000
    assert cli.command("dac gen sine 1k 1000")["f"] == 1000


def test_too_many_words(cli):
    reply = cli.request(" ".join(["w"] * 11))
    assert reply == {"error": "too many words", "ok": False}


def test_line_too_long(cli):
    reply = cli.request("x" * 150)
    assert reply["ok"] is False
    assert "too long" in reply["error"]
    # the interpreter is still in sync: the next line gets its own reply
    assert cli.command("mode json")["mode"] == "json"


def test_menu_enter_use_and_leave(cli):
    assert cli.command("dac")["menu"] == "dac"
    # in the menu, the name relative to the menu
    assert cli.command("gen sine 100 1000")["shape"] == "sine"
    # root commands and full names work from a menu
    assert cli.command("ps")["ok"]
    assert cli.command("dac gen square 100 1000")["shape"] == "square"
    assert cli.command("..")["menu"] == ""


def test_menu_root(cli):
    cli.command("dac")
    assert cli.command("/")["menu"] == ""
    # back at the root, a name relative to "dac" is unknown
    assert cli.request("gen sine 100 1000")["ok"] is False
