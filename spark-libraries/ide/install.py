from pathlib import Path
import os, shutil, subprocess, tkinter
here=Path(__file__).resolve().parent
home=Path.home()
data=Path(os.environ.get("XDG_DATA_HOME") or home/".local/share")
app=home/".local/lib/sparkide"
cmd=home/".local/bin/sparkide"
desk=data/"applications/sparkide.desktop"
icon=data/"icons/hicolor/256x256/apps/sparkide.png"
for d in [app,cmd.parent,desk.parent,icon.parent]:d.mkdir(parents=True,exist_ok=True)
if cmd.exists() and not cmd.is_symlink():
    raise SystemExit(f"Existing command at {cmd}. Move it before installing.")
for f in ['studio.py','engine.py','sparkide','sparkide.png','README.md']:
    shutil.copy2(here/f,app/f)
native=here.parent/"native"
(app/"native").mkdir(exist_ok=True)
for name in "spc sgcc sparks1 sparks.specs tiny.ld hello.sp rt.o audit.o hosted.o hosted-audit.o headless.o window.o".split():
    shutil.copy2(native/name,app/"native"/name)
(app/'sparkide').chmod(0o755)
if cmd.is_symlink():cmd.unlink()
cmd.symlink_to(app/'sparkide')
shutil.copy2(here/'sparkide.png',icon)
exe=str(cmd).replace('%','%%')
for c in ['\\','"','$','`']:exe=exe.replace(c,'\\'+c)
exe=exe.replace('\\','\\\\')
desk.write_text(f"""[Desktop Entry]
Type=Application
Name=SparkIDE
GenericName=Sparks IDE
Comment=Write, check and run Sparks programs
Exec="{exe}" %f
Icon={icon}
Terminal=false
Categories=Development;IDE;
Keywords=Sparks;SGCC;SparkBench;
StartupWMClass=SparkIDE
""")
for tool in ['update-desktop-database','kbuildsycoca6']:
    if shutil.which(tool):
        subprocess.run([tool]+([str(desk.parent)] if tool.startswith('update') else []),check=False)
print('Installed SparkIDE. Search your app menu or run sparkide.')
if str(cmd.parent) not in os.get_exec_path():
    print('Add ~/.local/bin to PATH in your shell startup file.')
