from cura.UI.WhatsNewPagesModel import WhatsNewPagesModel


def test_collect_ordinal_files_skips_missing_optional_folder(monkeypatch):
    debug_logs = []

    monkeypatch.setattr(
        "cura.UI.WhatsNewPagesModel.Resources.getPath",
        lambda resource_type, *parts: (_ for _ in ()).throw(FileNotFoundError("missing whats_new"))
    )
    monkeypatch.setattr(
        "cura.UI.WhatsNewPagesModel.Logger.logException",
        lambda *args, **kwargs: (_ for _ in ()).throw(AssertionError("missing optional folders should not log exceptions"))
    )
    monkeypatch.setattr(
        "cura.UI.WhatsNewPagesModel.Logger.log",
        lambda level, message, *args: debug_logs.append((level, message % args if args else message))
    )

    files, highest = WhatsNewPagesModel._collectOrdinalFiles(6, [".png"])

    assert files == {}
    assert highest == -1
    assert debug_logs == [("d", "Skipping optional 'whats_new' folder for resource-type 6")]
