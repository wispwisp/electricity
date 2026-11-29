# F14 Panel Printout Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** **File → Export panel picture…** saves the panel as a one-page A4 PDF or PNG, and **File → Print…** prints the same page. The page is meant for an electrician who assembles the panel from it. It shows the design, not the simulation, with the section written on every wire, a light enclosure inside, black text on white, and a title block.

**Architecture:**
- At export time a second, hidden `EditorScene` is built from the same `Project` with `SceneLook::Print`. It has its own fresh `Simulation`, so everything is off, nothing is tripped and nothing is burned.
- In that look the scene items draw for paper:
  - black text;
  - the enclosure SVG with its interior fill swapped to a light grey;
  - section labels in the current-label slots, dark on a white chip;
  - no load on/off buttons and no empty plug places.
- `PanelPrint` (new, `src/app/panelprint.*`):
  - owns that scene, lays out the A4 page (picture plus title block) and paints it with `QGraphicsScene::render`;
  - writes the PDF (`QPdfWriter`) and the PNG (`QImage`), and paints on a `QPrinter`.
- `MainWindow` adds the two File items, the save dialog, the print dialog and the error messages.
- The live scene is never touched.

**Tech Stack:** C++20, Qt 6.12 static (Core, Gui, Widgets, Svg, and now **PrintSupport**, already built in our Qt and listed in ADR 0004), Qt Test (offscreen GUI), Xvfb smoke run.

**Spec:** `docs/superpowers/specs/2026-11-28-f14-panel-printout-design.md`

## Global Constraints

- **Dependencies:** link `Qt6::PrintSupport` and nothing else new. No project-file change and no catalog change.
- **Every existing test passes unchanged.** New tests go in the new file `tests/gui/tst_printout.cpp` (target `tst_printout`). If an existing test fails, stop and report.
- **Object names:**
  - File menu items: `exportPictureAction` and `printAction`. Put them after `saveAsAction` with a separator before them, and keep the existing separator before `quitAction`.
  - Dialogs and boxes: `exportPictureDialog` (the `QFileDialog`), `printDialog` (the `QPrintDialog`). Errors reuse MainWindow's `fileErrorBox`.
- **Shortcut:** `printAction` takes `QKeySequence(Qt::CTRL | Qt::Key_P)`. `exportPictureAction` gets no shortcut.
- **Page:**
  - A4 with 15 mm margins, so the printable area is 180 × 267 mm in portrait and 267 × 180 mm in landscape.
  - The title block is 80 mm wide and `lines × 6 + 4` mm high, in the lower-right corner of the printable area. There is a 5 mm gap between the picture area and the title block.
  - The picture area is the full printable width by the printable height less the title block height and the gap. The picture keeps its aspect ratio, as large as fits, at the top and centred horizontally.
  - Orientation: whichever gives the larger picture scale; portrait on a tie.
- **Outputs:**
  - The PDF uses `QPdfWriter` at 300 dpi.
  - The PNG is the same page at 200 dpi: `QSize(qRound(210 / 25.4 * 200), qRound(297 / 25.4 * 200))` = **1654 × 2339** in portrait, swapped in landscape. Format `RGB32`, filled white, `dotsPerMeterX/Y` = `qRound(200 / 0.0254)` = 7874.
  - Files are written through `QSaveFile`.
- **Title block lines**, in order:
  - the project name, bold 11 pt;
  - the date, `QLocale(languageCode(currentLanguage())).toString(date, QLocale::ShortFormat)`, 9 pt;
  - "Wire sections in mm²", 9 pt;
  - "Al: aluminium", 9 pt, only when some wire is aluminium.
  - Black text, a 0.3 mm black frame, 3 mm inner padding, the project name elided to fit, and the app font (DejaVu Sans).
- **Section label:** `QLocale(languageCode(currentLanguage())).toString(section)`, plus `" Al"` for aluminium ("2.5", "2,5", "10", "2.5 Al"). "Al" is never translated.
- **Print colours:**
  - The enclosure interior `#34373c` becomes **`#f0f1f3`**.
  - Designations, the supply caption, the supply letters and load captions are `Qt::black`.
  - A section chip is black text on a white fill with a 0.3-unit black edge.
- **Project name:** `QFileInfo(filePath).completeBaseName()`, or MainWindow's existing `tr("Untitled")`. The suggested file name is `tr("%1 - panel").arg(name)` plus `.pdf`, in `Settings::savedFileFolder()`.
- **Strings, English source.** Enter these translations exactly. Run `cmake --build build --target update_translations` in each task that adds strings.

  Context `MainWindow`:

  | English | Russian | Kazakh |
  |---|---|---|
  | Export panel picture… | Экспорт изображения щита… | Қалқан суретін экспорттау… |
  | Print… | Печать… | Басып шығару… |
  | Export panel picture | Экспорт изображения щита | Қалқан суретін экспорттау |
  | PDF files (*.pdf) | Файлы PDF (*.pdf) | PDF файлдары (*.pdf) |
  | PNG images (*.png) | Изображения PNG (*.png) | PNG суреттері (*.png) |
  | %1 - panel | %1 - щит | %1 - қалқан |
  | Couldn't print the panel. | Не удалось напечатать щит. | Қалқанды басып шығару мүмкін болмады. |

  `Untitled` and `Can't save %1: %2` already exist in `MainWindow`; reuse them.

  Context `PanelPrint`:

  | English | Russian | Kazakh |
  |---|---|---|
  | Wire sections in mm² | Сечения проводов в мм² | Сым қималары мм²-мен |
  | Al: aluminium | Al: алюминий | Al: алюминий |

- **Not in scope:**
  - Qt's own print-dialog texts (Linux only, untranslated, as in any static Qt).
  - A Print button on the parts list.
  - Section labels on screen.
  - A tutorial step.
- **Red/green TDD:** run every new test red before writing code. Never weaken a test.
- **Commands:**
  - Build: `cmake --build build`.
  - One test: `ctest --test-dir build --output-on-failure -R tst_printout`.
  - Full suite: `ctest --test-dir build --output-on-failure`.
  - Quality gates: `scripts/quality_gates.sh`. It takes about 10 minutes, so run it with a 600000 ms timeout or in the background.
- **Commits:** every message starts with `F14: ` and ends with `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>`. Never `git push`.
- **File-dialog tests** read and write the real `~/.config/QtProject.conf` (`lastVisited`). Point `QSettings::NativeFormat` at a temp dir as `tst_partslist` does, and always type a full absolute path into a dialog.
- **Test helpers:** copy `onModal`, `typeText`, `fileNameField`, `typeInFileDialog` and `readAll` from `tests/gui/tst_partslist.cpp` into the new test's anonymous namespace. Each GUI test file keeps its own copies; that is the established pattern.

## Review Focus

- **A project never saved.** The title block and the suggested name use "Untitled" ("Untitled - panel.pdf"). Task 4 `exportSuggestsProjectName`.
- **A project saved as "ул. Абая 10.panel".** The suggestion is "ул. Абая 10 - panel.pdf", and typing "ул. Абая 10" with the PDF type writes "ул. Абая 10.pdf". Task 4 `exportSuggestsProjectName`.
- **Typing "x.png" while the PDF type is selected.** The typed suffix wins and a PNG is written, not "x.png.pdf". Task 4 `typedPngSuffixWritesPng`.
- **A 36-module, 3-row enclosure with devices in every row.** Still one page, with the picture inside the printable area and clear of the title block. Task 3 `largeEnclosureFitsOnePage`.
- **An empty project** (no devices, wires or loads). The export works and shows the supply and the light enclosure. Task 3 `emptyProjectExports`.

---

### Task 1: ADR 0037, section label text and the items' print look

**Files:**
- Create `docs/adr/0037-panel-printout.md`. Modify `docs/adr/README.md` (add a row) and `docs/roadmap.md` (F14: status ◐, a Design line and a decisions line as F13 has).
- Modify `src/app/sectiontext.h`/`.cpp`, `src/app/svgpixmap.h`/`.cpp` and `src/app/sceneitems.h`/`.cpp`.
- Create `tests/gui/tst_printout.cpp`. Register `add_gui_test(tst_printout gui/tst_printout.cpp)` in `tests/CMakeLists.txt`.

**Interfaces:**
- Produces:
  ```cpp
  // sectiontext.h
  // A wire's label on the printout: "2.5" with the current language's decimal separator, plus " Al"
  // for aluminium.
  QString sectionLabel(double section, Material material);

  // svgpixmap.h
  // The picture with its fill="#34373c" (an enclosure's interior) replaced by #f0f1f3, for paper;
  // one renderer per path.
  QSvgRenderer &printedRenderer(const QString &path);

  // sceneitems.h — each "for paper" switch is off by default; on, it changes only what is listed
  void PictureItem::setPrinted(bool printed);      // paints with printedRenderer()
  void DeviceItem::setPrinted(bool printed);       // designation in Qt::black
  void LoadItem::setPrinted(bool printed);         // caption in Qt::black; no on/off button; no
                                                   // empty plug-place outlines
  void CurrentLabelItem::setPrinted(bool printed); // black text, white chip, 0.3-unit black edge
  ```
- `Material` comes from `core/project.h`. `sectionText()` stays as it is.

- [ ] **Step 1: Write the ADR, the README row and the roadmap edit.**
  - ADR 0037, "Panel printout". It refines 0004, 0005, 0013 and 0015, and records:
    - The printout comes from a second `EditorScene` in `SceneLook::Print`, built from the live project with its own fresh `Simulation`, painted and discarded, so the live scene never changes.
    - The print look:
      - black text;
      - the enclosure interior `#34373c` swapped to `#f0f1f3` when the SVG is loaded (`printedRenderer`);
      - section labels in the current-label slots, dark on white;
      - no load buttons or empty plug places;
      - handles off, as a fresh simulation has them.
    - The page:
      - A4 with 15 mm margins, orientation by the larger scale;
      - the title block 80 mm wide, lower right;
      - the PDF via `QPdfWriter` at 300 dpi and the PNG the same page at 200 dpi;
      - printing via `QPrinter` and `QPrintDialog`, preset to A4 and the orientation, with the layout following whatever page the dialog leaves.
    - `Qt6::PrintSupport` is linked. Our Qt has no CUPS, so on Linux printing is print-to-PDF only. Accepted, to keep the binary free of `libcups`.
    - Export and Print are not tutorial actions.
  - Rejected alternatives:
    - switching the live scene into print mode (it disturbs the user's panel, and a failure leaves state behind);
    - painting from the model (duplicates all drawing);
    - separate print SVG files per enclosure (duplicated art);
    - enabling CUPS (a new shared-library dependency and a CI Qt rebuild).
  - Consequences:
    - A new scene item that draws in theme colours needs a print look.
    - A new enclosure SVG must use `#34373c` for its interior, or `printedRenderer` must learn the new fill.
    - Qt's own Linux print-dialog texts stay English.

- [ ] **Step 2: Write the failing tests in `tests/gui/tst_printout.cpp`.**
  - Class `TestPrintout`, with `initTestCase()` as in `tst_partslist`: temporary settings, native settings in a temp dir, English, `setupApplication(*qApp)`. The theme stays dark, the default.
  - Two helpers in the anonymous namespace:
    - `QImage renderRegion(QGraphicsScene &scene, const QRectF &source, qreal scale)`: a white `RGB32` image of `source.size() * scale`, with `scene.render(&painter, image.rect(), source)`.
    - `int darkPixels(const QImage &image)`: the count of pixels with `qGray < 128`.

  ```cpp
  void sectionLabelTexts();
  // English: sectionLabel(2.5, Copper) == "2.5"; sectionLabel(10, Copper) == "10";
  //          sectionLabel(2.5, Aluminium) == "2.5 Al"
  // installLanguage(Russian): sectionLabel(1.5, Copper) == "1,5"; (2.5, Aluminium) == "2,5 Al"
  // installLanguage(Kazakh):  sectionLabel(1.5, Copper) == "1,5"
  // (restore English at the end)

  void printedEnclosureHasLightInside();
  // for enclosure-12/24/36.svg: render printedRenderer(picturePath(name)) and svgRenderer(...) at
  // the view-box size on white; pixel (20, 20): qGray >= 230 printed, <= 80 on screen

  void printedDesignationIsBlack();
  // DeviceItem from deviceFromPreset(preset("breaker-1p-c16"), 0, 0), setDevice(device, "QF1"),
  // in a plain QGraphicsScene; renderRegion over designationItem()->sceneBoundingRect() at scale 8:
  // darkPixels == 0 before setPrinted(true) (light grey text on white), >= 10 after

  void printedLoadIsForPaper();
  // LoadItem lamp: PlacedLoad{type "ceiling-lamp", position (0, 0), power 10}, caption "Lamp 1";
  // the item is on (setOn(true)).
  //   caption region (captionRect()) at scale 8: darkPixels < 10 on screen (dark theme text),
  //   >= 10 printed
  //   buttonRect() region at scale 8: the printed image != the screen image
  // LoadItem socket with emptyPlaces {QRectF(0, 30, 36, 36)}: that region at scale 4, the printed
  //   image != the screen image

  void printedLabelIsDarkOnWhite();
  // CurrentLabelItem, setText("2.5"), on a scene whose background brush is mid grey (128):
  // the mean qGray over its boundingRect at scale 10 is <= 110 on screen, >= 180 printed,
  // and the printed image has >= 10 pixels with qGray <= 60 (the text)
  ```

- [ ] **Step 3: Run the tests and see them fail.**
  - Run: `cmake --build build && ctest --test-dir build --output-on-failure -R tst_printout`.
  - Expected: the build fails on the missing `sectionLabel`, `printedRenderer` and `setPrinted`.
  - Then add empty stubs: `setPrinted` storing nothing, `printedRenderer` returning `svgRenderer(path)`, `sectionLabel` returning `{}`. Run again and see each test fail on its assertions.

- [ ] **Step 4: Implement.**
  - `printedRenderer`: as `switchedOffRenderer` does, read the bytes and replace `fill="#34373c"` with `fill="#f0f1f3"`.
  - The items: store a `m_printed` flag, and branch in `paint()` (and in the `DeviceItem` designation colour) on it.

- [ ] **Step 5: Run the tests and see them pass.** Run the same command. Expected: all `tst_printout` tests PASS, and the full suite passes.

- [ ] **Step 6: Commit.**
  - Message: `F14: ADR 0037, section labels and the items' print look`.
  - Files: the ADR, README, roadmap, `sectiontext.*`, `svgpixmap.*`, `sceneitems.*`, `tests/gui/tst_printout.cpp` and `tests/CMakeLists.txt`.

### Task 2: The print scene

**Files:**
- Modify `src/app/editorscene.h`/`.cpp`.
- Test: `tests/gui/tst_printout.cpp`.

**Interfaces:**
- Consumes (Task 1):
  - `sectionLabel(double, Material)`;
  - `setPrinted(bool)` on `PictureItem`, `DeviceItem`, `LoadItem` and `CurrentLabelItem`.
- Produces:
  ```cpp
  // editorscene.h, before the class
  enum class SceneLook : std::uint8_t { Screen, Print };

  // The print look (ADR 0037): every item drawn for paper, the enclosure with its light inside,
  // the supply caption and letters black, and each wire's label its sectionLabel() whatever
  // currentsShown(); devices carry no current text. Nothing in the scene is edited or selected.
  EditorScene(Project &project, QUndoStack &undoStack, QObject *parent = nullptr,
              SceneLook look = SceneLook::Screen);
  ```
- Details:
  - In Print, every item that `syncDevices`, `syncLoads` and `syncWires` create gets `setPrinted(true)`. For a wire it's `currentLabel()->setPrinted(true)`.
  - `m_enclosure` gets `setPrinted(true)`. `m_supplyText` and every supply letter get `setColor(Qt::black)`.
  - In `syncLive`, a wire's label text is `sectionLabel(wire.section, wire.material)`. Look the wire up in `m_project.wires()` by the item's id. A device's current text is `""`.
  - The existing `placeCurrentLabels()` places the section labels unchanged.

- [ ] **Step 1: Write the failing tests.**
  - Fixture: a `Project` from `embeddedCatalog()` with `addRelayTutorialPanel` and `addTutorialLoads`, as `tst_partslist`'s `panel()` builds it.
  - Find items with `sceneItem()` and `dynamic_cast`.

  ```cpp
  void printSceneShowsDesignNotState();
  // live: EditorScene(project, undo) (Screen). Turn on every device and load through
  // live.simulation().setOn(id, true), then live.simulation().step(6) so KV1 closes.
  // Precondition: some live WireItem has a currentText() ending in " A".
  // print: EditorScene(project, undo2, nullptr, SceneLook::Print):
  //   every DeviceItem: !isOn(), currentText().isEmpty(), displayText().isEmpty()
  //   every LoadItem: !isRunning(), !isBurned()
  //   every WireItem w of project.wires(): currentText() == sectionLabel(w.section, w.material)
  //   every pair of visible wire labels: sceneBoundingRects don't intersect
  //   print.selectedItems().isEmpty()
  // and afterwards the live scene still has that wire's current text and every device on

  void printSceneLabelsAluminium();
  // one panel wire set to Material::Aluminium via project.updateWire (2.5 mm² load line l1:L→l2:L):
  // its print label == "2.5 Al"

  void printSceneTextIsDark();
  // project with one device (breaker-1p-c16 at 0,0); print scene, dark theme:
  //   designation region at scale 8: dark fraction between 0.02 and 0.5
  //   first "supplyLetter" item's region at scale 8: darkPixels >= 5
  // control in the same test: the Screen scene's designation region has dark fraction > 0.5

  void printSceneEnclosureIsLight();
  // empty project; print scene: renderRegion(QRectF(18, 18, 4, 4), 4) mean qGray >= 230
  ```

- [ ] **Step 2: Run them and see them fail.** The build fails on `SceneLook`. Add the enum and the parameter, ignored, and see the assertions fail.

- [ ] **Step 3: Implement the Print look in `EditorScene`** as described in Interfaces.

- [ ] **Step 4: Run `tst_printout` and the full suite.** Expected: all PASS.

- [ ] **Step 5: Commit.** Message: `F14: the print scene shows the design with section labels`.

### Task 3: PanelPrint, the page, PDF, PNG and printer

**Files:**
- Create `src/app/panelprint.h`/`.cpp`, and add both to `electricity_lib` in `src/app/CMakeLists.txt`.
- Modify the root `CMakeLists.txt` (add `PrintSupport` to `find_package(Qt6 … COMPONENTS …)`) and `src/app/CMakeLists.txt` (link `Qt6::PrintSupport` PUBLIC on `electricity_lib`).
- Test: `tests/gui/tst_printout.cpp`.

**Interfaces:**
- Consumes (Task 2): `EditorScene(project, undoStack, nullptr, SceneLook::Print)`.
- Produces:
  ```cpp
  // panelprint.h
  struct PageLayout
  {
      QRectF picture;    // the picture's target, aspect ratio kept
      QRectF titleBlock; // the lower-right corner
  };
  // The page's printable area, all sizes in one unit (Global Constraints, Page).
  [[nodiscard]] PageLayout layoutPage(QSizeF printable, QSizeF picture, QSizeF titleBlock,
                                      qreal gap);
  // A4 with 15 mm margins: portrait or landscape, whichever gives the picture the larger scale in
  // layoutPage with a 5 mm gap; portrait on a tie. titleBlock in mm.
  [[nodiscard]] QPageLayout::Orientation bestOrientation(QSizeF picture, QSizeF titleBlock);
  // The title block's lines (Global Constraints), in the current language.
  [[nodiscard]] QStringList titleBlockLines(const Project &project, const QString &projectName,
                                            QDate date);

  // The panel drawn for paper (ADR 0037): a print scene of the project, never the live one.
  class PanelPrint
  {
      Q_DECLARE_TR_FUNCTIONS(PanelPrint)
  public:
      PanelPrint(Project &project, QString projectName, QDate date);
      [[nodiscard]] EditorScene &scene();
      // scene rect of the picture: the united sceneBoundingRect() of every visible top-level
      // item, plus 4 units on every side
      [[nodiscard]] QRectF pictureRect() const;
      [[nodiscard]] QSizeF titleBlockSize() const; // mm: 80 × (lines × 6 + 4)
      [[nodiscard]] QPageLayout::Orientation orientation() const;
      // Paints the picture and the title block into printable, in device coordinates; millimetres
      // become device units through the device's logicalDpiX().
      void paint(QPainter &painter, const QRectF &printable);
      // "" on success, else the reason (QSaveFile's or the painter's)
      [[nodiscard]] QString writePdf(const QString &path);
      [[nodiscard]] QString writePng(const QString &path);
      // Paints on the printer's page as it is set now; false if painting can't begin.
      bool print(QPrinter &printer);

  private:
      Project &m_project;
      QUndoStack m_undoStack; // before m_scene
      EditorScene m_scene;
      QString m_projectName;
      QDate m_date;
  };
  ```
- `writePdf`:
  - `QSaveFile`, then `QPdfWriter` with `QPageLayout(A4, orientation(), QMarginsF(15, 15, 15, 15), Millimeter)` at resolution 300.
  - `printable` = `QRectF(QPointF(0, 0), pageLayout().paintRectPixels(300).size())`.
- `writePng`: the image per Global Constraints. `printable` is the image rect less `qRound(15 / 25.4 * 200)` = 118 px on each side. Save with `image.save(&file, "PNG")` and commit.
- `print`: `printable` from `printer.pageLayout().paintRectPixels(printer.resolution())`, at the origin. If `QPainter::begin` fails, return false.

- [ ] **Step 1: Write the failing tests.**

  ```cpp
  void layoutFitsPictureAboveTitleBlock();
  // layoutPage({180, 267}, {300, 420}, {80, 22}, 5):
  //   picture ≈ QRectF(4.2857, 0, 171.4286, 240), titleBlock == QRectF(100, 245, 80, 22)
  // layoutPage({180, 267}, {600, 300}, {80, 22}, 5): picture ≈ QRectF(0, 0, 180, 90)
  // (≈: each coordinate within 0.01)

  void orientationByShape();
  // bestOrientation({300, 420}, {80, 22}) == Portrait; bestOrientation({600, 300}, {80, 22}) ==
  // Landscape

  void titleBlockTexts();
  // tutorial panel (relay + loads), QDate(2026, 11, 28):
  //   English: {"Flat 12", QLocale("en").toString(date, ShortFormat), "Wire sections in mm²"}
  //   one wire aluminium: the same plus "Al: aluminium"
  //   Russian (installLanguage): {"Flat 12", "28.11.2026", "Сечения проводов в мм²"}
  //   titleBlockSize() == QSizeF(80, 22) with 3 lines, QSizeF(80, 28) with 4

  void pngIsA4At200Dpi();
  // tutorial panel, dark theme; writePng(temp/"panel.png") == "":
  //   QImage size == (orientation() == Portrait ? QSize(1654, 2339) : QSize(2339, 1654))
  //   pixel(0, 0) == white; dotsPerMeterX() == 7874
  //   the title block's pixel rect (layoutPage of the printable px, pictureRect().size(),
  //   titleBlockSize() in px, gap in px) has darkPixels >= 100
  //   the tutorial picture's scale is >= 0.4 mm per scene unit (labels readable on A4):
  //   layoutPage in mm (printable for orientation(), pictureRect().size(), titleBlockSize(), 5)
  //   .picture.width() / pictureRect().width() >= 0.4

  void pdfIsA4();
  // writePdf(temp/"panel.pdf") == ""; starts with "%PDF"; /MediaBox is 595.28 × 841.89 (± 1) in
  // portrait, swapped in landscape, per orientation()

  void printPaintsThePage();
  // QPrinter printer; setOutputFormat(PdfFormat); setOutputFileName(temp/"printed.pdf");
  // print(printer) is true; the file starts with "%PDF"

  void writeFailureReturnsError();
  // writePng("/nonexistent-dir/x.png") and writePdf("/nonexistent-dir/x.pdf") are not empty

  void largeEnclosureFitsOnePage();           // Review Focus
  // project.setEnclosure("enclosure-36"); breaker-1p-c16 at (row r, module 0) for r = 0, 1, 2;
  // layoutPage in mm for orientation(): picture inside QRectF(0, 0, printable) and not
  // intersecting titleBlock; writePng succeeds with the A4 size for orientation()

  void emptyProjectExports();                 // Review Focus
  // empty project: writePng and writePdf return ""; the PNG's pixel(0, 0) is white
  ```

- [ ] **Step 2: Run them and see them fail.** The build fails on `panelprint.h`. Add the header with stub bodies, and see the assertions fail.

- [ ] **Step 3: Implement `panelprint.cpp`, the CMake changes and the strings.** Then run `cmake --build build --target update_translations` and enter the `PanelPrint` translations.

- [ ] **Step 4: Run `tst_printout` and the full suite, including `translations_complete`.** Expected: all PASS.

- [ ] **Step 5: Commit.** Message: `F14: PanelPrint lays out the page and writes PDF, PNG and the printer`.

### Task 4: File → Export panel picture… and File → Print…

**Files:**
- Modify `src/app/mainwindow.h`/`.cpp`.
- Test: `tests/gui/tst_printout.cpp`.

**Interfaces:**
- Consumes (Task 3): `PanelPrint`, `withSuffix()` from `filesuffix.h`, `Settings::savedFileFolder()`/`saveFileFolder()`, and `showFileError()`.
- Produces (MainWindow, public):
  ```cpp
  // Writes the printout to path, a PNG if its suffix is .png (case-insensitively), else a PDF;
  // false, after the file error box ("Can't save %1: %2"), if it can't.
  bool exportPanelPicture(const QString &path);
  ```
- **Export flow** (private slot, on `exportPictureAction`):
  1. `QFileDialog` titled `tr("Export panel picture")`, starting at the suggested name. Its filters are `tr("PDF files (*.pdf)")` and `tr("PNG images (*.png)")`, PDF selected.
  2. `AcceptSave`, `setDefaultSuffix("pdf")`, and on `filterSelected` set the default suffix to that filter's.
  3. After `exec()`, the suffix is the typed name's when it's `pdf` or `png` (case-insensitively); otherwise the selected filter's.
  4. `withSuffix(this, typed, suffix)`; an empty result stops.
  5. `exportPanelPicture(path)`; on success, `Settings::saveFileFolder(dir)`.
- **Print flow** (on `printAction`):
  1. `PanelPrint print(project(), name, QDate::currentDate())`.
  2. `QPrinter printer(QPrinter::HighResolution)` with `setPageLayout(QPageLayout(A4, print.orientation(), QMarginsF(15, 15, 15, 15), Millimeter))`.
  3. `QPrintDialog dialog(&printer, this)`, objectName `printDialog`. If `exec()` is accepted, call `print.print(printer)`.
  4. If that returns false, `showFileError(tr("Couldn't print the panel."))`.
- Neither action goes through `allows()`. Neither changes the undo stack or `isWindowModified()`.

- [ ] **Step 1: Write the failing tests.**
  - `createWindow`, `relayPanelInWindow` and `cleanup` work as in `tst_partslist`.
  - The print dialog's file field is the `QLineEdit` named `filename` inside the `QPrintDialog`. If Qt 6.12 names it differently, use the real name and say so in a comment.

  ```cpp
  void fileMenuHasExportAndPrint();
  // fileMenu actions, in order: … saveAsAction, separator, exportPictureAction, printAction,
  // separator, quitAction; printAction->shortcut() == QKeySequence(Qt::CTRL | Qt::Key_P);
  // texts "Export panel picture…" and "Print…"

  void exportPdfByDialog();
  // relay panel in window; onModal<QFileDialog>(type temp/"dlg.pdf", trigger the File menu item,
  // "exportPictureDialog"); the file starts with "%PDF"; isWindowModified() unchanged

  void exportPngByFilter();
  // in the dialog: selectNameFilter("PNG images (*.png)"), then type temp/"byfilter" → the file
  // temp/"byfilter.png" exists and QImage loads it

  void typedPngSuffixWritesPng();             // Review Focus
  // PDF filter left selected, type temp/"typed.png" → temp/"typed.png" loads as a QImage;
  // temp/"typed.png.pdf" doesn't exist

  void exportSuggestsProjectName();           // Review Focus
  // untitled: the dialog's selectedFiles().value(0) ends with "Untitled - panel.pdf"
  // after Save As temp/"ул. Абая 10.panel": it ends with "ул. Абая 10 - panel.pdf"; typing
  // temp/"ул. Абая 10" writes temp/"ул. Абая 10.pdf"

  void exportLeavesCanvasAlone();
  // relay panel; every device and load on via window->simulation().setOn, simulation().step(6);
  // scene->select("d4"); export a PNG by the dialog; then scene->selectedDeviceId() == "d4",
  // every DeviceItem isOn(), and some WireItem's currentText() ends with " A"

  void failedExportShowsMessage();
  // onModal<QMessageBox>(…, exportPanelPicture("/nonexistent-dir/x.pdf"), "fileErrorBox"):
  // returns false, text starts with "Can't save x.pdf:"

  void printByDialog();
  // onModal<QPrintDialog>: set the "filename" field to temp/"printed.pdf", accept; the file
  // starts with "%PDF"

  void printCancelledWritesNothing();
  // onModal<QPrintDialog>: set the "filename" field to temp/"printed-cancel.pdf", then reject();
  // afterwards QApplication::activeModalWidget() is nullptr (no fileErrorBox) and the file doesn't
  // exist

  void exportAndPrintWorkDuringTutorial();
  // createWindow; window->startTutorial(5); the tutorialStepLabel text is remembered; export a PNG
  // by the dialog → the file exists; print to temp/"tutorial.pdf" by printDialog → the file exists;
  // tutorialStepLabel text unchanged

  void commandsTranslate();
  // installLanguage(Russian): exportPictureAction->text() == "Экспорт изображения щита…",
  // printAction->text() == "Печать…"
  ```

- [ ] **Step 2: Run them and see them fail.** Expected: the build fails on `exportPanelPicture`. Add it as a stub returning false, and see each test fail.

- [ ] **Step 3: Implement the two actions, their `retranslateUi` lines and the strings.** Then run `update_translations` and enter the `MainWindow` translations.

- [ ] **Step 4: Run `tst_printout` and the full suite.** Expected: all PASS.

- [ ] **Step 5: Commit.** Message: `F14: File → Export panel picture… and Print…`.

### Task 5: Scenario test, screenshots, smoke run, gates, roadmap done

**Files:**
- Test: `tests/gui/tst_printout.cpp`.
- Modify `docs/roadmap.md` (F14 ☑).

- [ ] **Step 1: Write `scenarioTutorialPanel()`.** This is the spec's scenario, steps 1–7, by real menu clicks and dialogs, in the dark theme:
  1. Relay tutorial panel with loads. Turn everything on, `step(6)`, and select QF3. Take a screenshot with `saveScreenshot(*window, "f14", "live")`.
  2. Export a PNG by the dialog. Assert:
     - the A4 200 dpi size for `PanelPrint(...).orientation()`;
     - pixel (0, 0) is white;
     - the canvas is unchanged (QF3 selected, devices on, currents shown).

     Save the PNG with `saveScreenshot(QPixmap::fromImage(png), "f14", "printout-en")`.
  3. Export a PDF by the dialog. Assert A4 per the orientation.
  4. Print to a file through `printDialog`. Assert a `%PDF` file.
  5. `exportPanelPicture` to `/nonexistent-dir/x.png` shows `fileErrorBox`.
  6. `installLanguage(Russian)`, export a PNG and save it as `printout-ru`. Do the same in Kazakh as `printout-kk`.
  7. `startTutorial(5)`, then export and print. The step label is unchanged.

  This test is written after Tasks 1–4, so it passes at once. Before the next step, run it once with the `exportPictureAction` connection commented out and see it fail, then restore it.
- [ ] **Step 2: Run `tst_printout` and the full suite.** Expected: all PASS.
- [ ] **Step 3: Look at the screenshots.** Open `build/screenshots/f14-printout-en.png`, `-ru.png`, `-kk.png` and `f14-live.png`. Check:
  - the section labels on every wire: 10 on the feed and the panel's 10 mm² wires, 6 on the breaker links, 2.5 on the socket lines, 1.5 on the lighting line;
  - "2,5" and "1,5" in ru and kk;
  - handles off, the relay display dark, no current labels, no glow or burn marks;
  - the light enclosure inside with black designations;
  - grey rails and bars;
  - the title block text and date in each language;
  - nothing cut off at the page edges.

  If anything is wrong, fix the code, not the test, and rerun.
- [ ] **Step 4: Smoke-test the real binary.** Run `xvfb-run -a -s "-screen 0 1600x900x24" sh -c './build/electricity & sleep 3; import -window root build/screenshots/f14-smoke.png; kill $!'` and check that the window comes up dark with the File menu present. If it crashes, get a backtrace with `gdb -batch -ex run -ex bt --args ./build/electricity`.
- [ ] **Step 5: Quality gates.** Run `scripts/quality_gates.sh` with a 600000 ms timeout. Fix every clang-format, clang-tidy and cppcheck finding, rerun until green, and commit the fixes as `F14: quality gate findings`.
- [ ] **Step 6: Mark the roadmap done and commit.**
  - Set F14 to ☑ in `docs/roadmap.md`, and add the **Scenario test** line made concrete, as F13's is.
  - Commit `tests/gui/tst_printout.cpp` and `docs/roadmap.md` as `F14: scenario test, roadmap done`.
