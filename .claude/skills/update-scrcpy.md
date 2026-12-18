# Skill: Update scrcpy Submodule

## Trigger
When updating the scrcpy fork to a new version or switching branches.

## Workflow

### 1. Check Current Status
```bash
cd app/scrcpy
git status
git log --oneline -5
```

### 2. Update Submodule
```bash
cd /Users/san/Projects/FUP
git submodule update --remote app/scrcpy
cd app/scrcpy
git checkout main
git pull origin main
```

### 3. Rebuild scrcpy
```bash
# Follow scrcpy build instructions
# Typically: meson setup build && ninja -C build
```

### 4. Update Desktop Build
```bash
cd app
qmake fup.pro
make clean
make
```

### 5. Test Screen Mirroring
- Connect Android device
- Launch an app from FUP
- Verify scrcpy window appears on desktop
- Test virtual display mode
- Test audio streaming (if applicable)

### 6. Commit Changes
```bash
cd /Users/san/Projects/FUP
git add app/scrcpy
git commit -m "Update scrcpy submodule to latest"
```

## Checklist
- [ ] Submodule updated to latest
- [ ] scrcpy rebuilt successfully
- [ ] Desktop app rebuilt
- [ ] Screen mirroring tested
- [ ] Virtual display tested
- [ ] Audio streaming tested
- [ ] Changes committed

## Notes
- scrcpy fork: `github.com/rsanjuan87/scrcpy`
- Branch: `main`
- Custom features: per-app windows, virtual display support
- Always test after updating — scrcpy API may change
