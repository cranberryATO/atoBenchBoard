"""System commands: tasks, UART counters.

The tests run on either CLI (UART or USB): each has its own task, CLI_*.
"""

TASK_STATES = set("XRBSD?")


def test_ps_lists_the_tasks(cli):
    tasks = cli.command("ps")["tasks"]
    names = {t["name"] for t in tasks}
    assert {"CLI_UART1", "CLI_USB", "USB", "IDLE"} <= names
    for t in tasks:
        assert t["state"] in TASK_STATES
        assert isinstance(t["prio"], int)
        assert t["stack"] > 0, f"{t['name']}: stack exhausted"


def test_ps_the_cli_task_is_running(cli):
    tasks = cli.command("ps")["tasks"]
    # the CLI of the test is running the command, the other one waits
    running = [t["name"] for t in tasks if t["state"] == "X"]
    assert len(running) == 1 and running[0].startswith("CLI_")


""" def test_stats_counters(cli):
    reply = cli.command("stats")
    for key in ("tx_dropped_bytes", "rx_errors", "tx_errors",
                "rx_restart_failures"):
        assert isinstance(reply[key], int)
    # writes of the CLI are blocking: nothing is ever dropped
    assert reply["tx_dropped_bytes"] == 0
 """
