# Run on a private X11 display with a RelWithDebInfo binary:
# xvfb-run -a -s '-screen 0 1600x1000x24' gdb -q -batch \
#   -x tools/native-midi-startup-regression.gdb \
#   autobuild/RelWithDebInfo/App/NextStudio_artefacts/RelWithDebInfo/NextStudio
#
# The debug-shell sandbox protects normal settings/recovery data. This fixture
# uses a virtual MIDI device and no instrument or physical controller. It forces
# an early, already-delivered initial selection followed by a routing reset;
# neither a later user selection nor a device notification may repair startup.
# GDB function calls are confined to the message thread during setupEdit().
set pagination off
set confirm off
set print thread-events off
set breakpoint pending off

python
from pathlib import Path
import gdb


def select_setup_frame():
    frame = gdb.newest_frame()
    while frame is not None:
        if frame.name() == "MainComponent::setupEdit":
            frame.select()
            return
        frame = frame.older()
    raise RuntimeError("Expected to stop inside MainComponent::setupEdit")


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


try:
    locations = gdb.decode_line("MainComponent::setupEdit")[1]
    require(bool(locations), "Missing setupEdit debug symbols")
    source = Path(locations[0].symtab.fullname())
    lines = source.read_text().splitlines()

    def source_line(marker):
        matches = [i for i, line in enumerate(lines, 1) if marker in line]
        require(len(matches) == 1, "Missing or ambiguous source marker: " + marker)
        return f"{source}:{matches[0]}"

    before_editor = gdb.Breakpoint(source_line("m_editComponent = std::make_unique<EditComponent>"))
    gdb.execute("run --debug-shell")
    select_setup_frame()

    # Seed the selected MIDI track while the real owner is still constructing
    # its first edit. Complete virtual-device creation before resetting routing,
    # so a late device arrival cannot conceal the missing startup reconciliation.
    gdb.execute("print EngineHelpers::addAudioTrack(true, juce::Colours::red, *m_editViewState)")
    gdb.execute("print juce::MessageManager::getInstance()->runDispatchLoopUntil(1000)")
    gdb.execute("call bindComputerMidiKeyboard(m_edit.get(), 0)")
    gdb.execute("call m_selectionManager.sendSynchronousChangeMessage()")

    reconcile = "EngineHelpers::updateMidiInputFocusToSelection(*m_editViewState, (juce::UndoManager*)0)"
    require(bool(gdb.parse_and_eval(reconcile)),
            "Fixture could not establish its initial virtual-keyboard route")
    require(bool(gdb.parse_and_eval("EngineHelpers::initialiseMidiInputRouting(*m_editViewState)")),
            "Fixture did not clear the initial automatic route")

    before_editor.delete()
    after_editor = gdb.Breakpoint(source_line("m_header = std::make_unique<HeaderComponent>"))
    gdb.execute("continue")
    select_setup_frame()

    # This diagnostic call would repair a missing route, so its return value is
    # the assertion: setupEdit itself must have done the work already. This fails
    # on the old owner even though the routing-model tests alone would pass.
    require(not bool(gdb.parse_and_eval(reconcile)),
            "Startup left the selected MIDI track unrouted until another focus update")
    require(not bool(gdb.parse_and_eval(reconcile)),
            "Repeated reconciliation was not idempotent")
    print("PASS: setupEdit restored initial MIDI focus without a later notification", flush=True)
    gdb.execute("kill")
    gdb.execute("quit 0")
except Exception as error:
    print("FAIL: " + str(error), flush=True)
    if gdb.selected_inferior().pid:
        gdb.execute("kill")
    gdb.execute("quit 1")
end
