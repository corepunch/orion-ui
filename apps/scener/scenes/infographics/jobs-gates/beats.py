# Absolute cue seconds, visual headline, graphic recipe, labels, and takeaway.
CHAPTERS = [
 ("1997 / BOSTON", "The rival on the screen", [
  (0, "Steve Jobs vs. Bill Gates", "set:boston:Stage", ["Steve Jobs", "Macworld Boston"], "August 1997  /  The room expects an Apple comeback."),
  (14, "The face in the giant screen", "stage", ["BILL GATES", "STEVE JOBS"], "Microsoft appears at an Apple keynote."),
  (29, "Why would a rival help?", "versus", ["Apple", "Microsoft"], "Two rivals. One announcement."),
  (44, "Rewind to the beginning", "timeline", ["1975|Altair BASIC", "1977|Apple II", "1981|IBM PC", "1984|Macintosh", "1997|Boston"], "The story begins before either company owned a platform.")]),
 ("1975–76 / TWO WORKSHOPS", "What can a computer be?", [
  (60, "A computer with switches", "set:terminal:Altair", ["Altair 8800", "MITS  /  1975"], "Before the desktop, there was the front panel."),
  (77, "Make the machine answer", "flow", ["Altair|altair", "BASIC|code", "A program|terminal"], "Bill Gates and Paul Allen sell a way to program the kit."),
  (94, "Wozniak builds a board", "set:garage:Stage", ["Apple I", "Homebrew era  /  1976"], "Steve Wozniak designs it; Steve Jobs helps make it a business."),
  (112, "Two things to sell", "versus", ["The computer|crt", "The language|code"], "The computer can be a product. So can what it runs.")]),
 ("1977–79 / APPLE II", "From hobby to business", [
  (130, "A computer you could buy", "hero", ["Apple II|apple2", "1977"], "Case, keyboard and color graphics make the machine approachable."),
  (149, "The spreadsheet pays for the computer", "sheet", ["VISICALC", "Change an input", "Totals update"], "Sometimes the reason to buy the hardware is one application."),
  (168, "A language travels", "network", ["BASIC|code", "Computer A|crt", "Computer B|terminal", "Computer C|apple2"], "Microsoft adapts and licenses BASIC across machines."),
  (186, "Two ways to grow", "paired", ["Apple|HARDWARE → APPS → BUYERS", "Microsoft|LANGUAGES → MACHINES → CUSTOMERS"], "Apple sells a complete system. Microsoft goes where the machines are.")]),
 ("1980–83 / IBM PC", "The deal that scaled", [
  (205, "IBM enters the room", "set:terminal:PC", ["IBM PC", "Model 5150  /  1981"], "IBM assembles a PC with outside parts and outside software."),
  (225, "An operating system, sourced", "flow", ["Seattle Computer|disk", "Microsoft|doc", "IBM PC DOS|pc"], "Microsoft adapts 86-DOS for IBM."),
  (245, "Other badges, familiar software", "network", ["MS-DOS|disk", "IBM PC|pc", "Compaq|crt", "Other compatibles|terminal"], "Microsoft retains the ability to license DOS to other manufacturers."),
  (265, "The compatibility loop", "loop", ["Compatible PCs|pc", "More buyers|crowd", "More software|code"], "More machines that run the same apps make the platform harder to leave.")]),
 ("1979–83 / XEROX PARC", "The desktop before the Mac", [
  (285, "Rewind: a research lab", "hero", ["Xerox PARC|alto", "Apple visits in 1979"], "A research system already makes computing feel visual."),
  (303, "Point. Click. Drag.", "desktop", ["Pointer", "Window", "Icon"], "A mouse and a graphical interface turn commands into visible actions."),
  (324, "From lab to shop floor", "flow", ["Alto|alto", "Apple Lisa|crt", "Macintosh|mac"], "Ideas travel; teams rebuild them for different products and prices."),
  (345, "An idea is not a finished product", "paired", ["In the lab|MOUSE  /  WINDOWS  /  GRAPHICS", "At the store|COST  /  TOOLS  /  DESIGN"], "Research, engineering and commercialization are different jobs.")]),
 ("1984 / MACINTOSH", "The computer that spoke", [
  (365, "Hello, Macintosh", "set:mac:Stage", ["Macintosh", "January 1984"], "A compact computer makes the graphical desktop the main event."),
  (383, "Make a picture, move a file", "desktop", ["MacPaint", "Select", "Drag"], "Drawing and organizing files become actions you can see."),
  (402, "Microsoft is on the Mac", "flow", ["Macintosh|mac", "Microsoft apps|code", "Mac users|crowd"], "The supplier and the rival can be the same company."),
  (422, "A Mac needs something to run", "loop", ["Buyers|crowd", "Developers|code", "Mac apps|mac"], "Without applications, even a great interface is a demonstration.")]),
 ("1983–85 / WINDOWS", "Two graphical bets", [
  (440, "Windows is announced", "hero", ["Microsoft Windows|win", "Announced 1983"], "Microsoft promises a graphical environment for DOS PCs."),
  (462, "A complete Mac. A layer on DOS.", "versus", ["Built into the Mac|mac", "Runs on DOS PCs|pc"], "The desktop ideas overlap. The distribution strategies differ."),
  (485, "Windows 1.0 finally ships", "desktop", ["Tiled windows", "Runs on DOS", "November 1985"], "The first release is nowhere near an overnight takeover."),
  (506, "Similar ideas, disputed rights", "flow", ["1985 license|doc", "Later releases|win", "1988 lawsuit|doc"], "A licensing agreement and a later court dispute are not the same event.")]),
 ("1985 / APPLE BOARDROOM", "Jobs loses the company", [
  (530, "Rewind a few months", "timeline", ["1984|Macintosh", "1985|Board split", "1985|Jobs resigns", "1985|Windows 1.0"], "The Apple leadership fight comes before Windows 1.0 ships."),
  (548, "The sales problem", "versus", ["Early excitement|mac", "Harder to sustain|doc"], "A dramatic launch cannot fix price, limits and a small software library."),
  (568, "The board backs Sculley", "split", ["Jobs|jobs", "Sculley|doc"], "Jobs loses operating authority and resigns in September 1985."),
  (588, "Jobs's next acts", "split", ["NeXT|cube", "Pixar|lamp"], "One company builds workstations. The other builds a new kind of film studio.")]),
 ("1990–95 / WINDOWS", "The network takes over", [
  (605, "Windows 3.0 changes the picture", "desktop", ["Program Manager", "Apps", "1990"], "The graphical layer is now a compelling way to use the PC."),
  (625, "The loop gets stronger", "loop", ["PC makers|pc", "Customers|crowd", "Developers|code"], "A growing audience gives more developers a reason to build for Windows."),
  (645, "Start", "desktop", ["Windows 95", "Start menu", "1995"], "The Start button makes the Windows desktop instantly recognizable."),
  (665, "Different boxes, familiar desktop", "network", ["Windows|win", "Home|crt", "School|terminal", "Office|pc"], "Distribution becomes a bigger advantage than one machine's features.")]),
 ("1996–97 / APPLE + NEXT", "The return begins", [
  (685, "Apple needs a new foundation", "paired", ["What users see|MAC DESKTOP", "What must change|OPERATING SYSTEM"], "A cleaner message won't replace an aging operating system."),
  (702, "Apple buys NeXT", "flow", ["NeXT|cube", "Acquisition|doc", "Apple|mac"], "Announced December 1996. Completed in 1997."),
  (719, "Jobs is back", "hero", ["Steve Jobs|jobs", "Back at Apple  /  1997"], "The deal brings Apple both software technology and its co-founder."),
  (737, "Will Office stay on the Mac?", "versus", ["Mac buyers|mac", "Microsoft Office|doc"], "Customers want to know whether their essential software will remain.")]),
 ("1997 / BOSTON AGAIN", "The deal behind the screen", [
  (755, "Back to the keynote", "set:boston:Stage", ["Macworld Boston", "August 1997"], "Now the appearance of Microsoft's CEO makes more sense."),
  (776, "Four commitments in the deal", "contracts", ["Office|5-year commitment", "Patents|Cross-license", "Browser|IE as default", "Shares|$150M, nonvoting"], "An agreement about the future of the Mac, not an acquisition."),
  (799, "Default does not mean only", "flow", ["New Mac|mac", "IE default|web", "Other choices|doc"], "Internet Explorer becomes the default; users can change it."),
  (821, "Money and a signal", "versus", ["$150 million|doc", "Office stays|mac"], "The investment was nonvoting stock. The commitment had value of its own.")]),
 ("CODA / THE PLATFORM", "Who won?", [
  (840, "Two approaches survived", "paired", ["Apple|THE WHOLE PRODUCT", "Microsoft|THE COMMON LAYER"], "A tightly designed product and a broadly licensed platform can both win."),
  (855, "Rivals can need one another", "versus", ["Apple|jobs", "Microsoft|gates"], "A software maker wants customers. A computer maker wants software."),
  (870, "Not just two men", "network", ["Personal computing|crt", "Engineers|code", "Companies|doc", "Users|crowd"], "Wozniak, Allen, PARC, IBM, developers and customers all shaped the outcome."),
  (884, "Who gets to set the rules?", "end", ["Steve Jobs", "Bill Gates"], "The fight was over who would define the platform.")])
]
