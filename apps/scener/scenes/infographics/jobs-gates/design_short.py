#!/usr/bin/env python3
"""Build the three-minute cut as native Scener XML."""
from pathlib import Path
import xml.etree.ElementTree as ET

from design_spatial import spatial_diagram

from design import (
    INK, CREAM, MUTED, EDGE, COLORS, AMBER,
    add, arrive, cinema, label, rect
)

HERE = Path(__file__).parent
DURATION = 180
BEATS = [
 (0, "1997 / BOSTON", "Steve Jobs vs. Bill Gates", "hero", ["Apple|mac", "Macworld Boston"], "Who gets to set the rules?", 0, 0),
 (9, "1997 / BOSTON", "The rival on the screen", "versus", ["Apple|mac", "Microsoft|code"], "Why would the Mac need its biggest rival?", 0, 1),
 (18, "1975 / ALTAIR", "Make the machine answer", "flow", ["Altair 8800|altair", "BASIC|code", "A program|terminal"], "Bill Gates and Paul Allen find a market for software.", 2, 5),
 (28, "1976–77 / APPLE", "From board to computer", "versus", ["Apple I|terminal", "Apple II|apple2"], "Wozniak's design becomes a computer you can put on a desk.", 3, 10),
 (38, "1979 / VISICALC", "One application changes the deal", "sheet", ["VISICALC", "Price changes", "Totals update"], "A useful program gives people a reason to buy the machine.", 3, 9),
 (49, "1981 / IBM PC", "IBM builds a PC", "flow", ["Outside parts|pc", "Published design|doc", "Needs an OS|disk"], "IBM turns to outside suppliers, including Microsoft.", 4, 12),
 (59, "1981 / DOS", "One deal. More than one buyer.", "flow", ["86-DOS|disk", "Microsoft|doc", "PC DOS / MS-DOS|pc"], "Microsoft could license DOS to other computer makers.", 4, 13),
 (70, "1980s / THE COMPATIBLES", "The compatibility loop", "loop", ["Compatible PCs|pc", "More buyers|crowd", "More apps|code"], "Each compatible machine makes the same software more valuable.", 4, 15),
 (83, "1979 / XEROX PARC", "Point. Click. Drag.", "desktop", ["A graphical desktop", "Window", "Document"], "PARC demonstrated ideas that Apple developed into products.", 5, 17),
 (95, "1984 / MACINTOSH", "A desktop built into the Mac", "desktop", ["MacPaint", "Select", "Drag"], "The mouse and graphical desktop come with the machine.", 6, 21),
 (106, "1983–85 / TWO BETS", "Partners and competitors", "versus", ["Microsoft apps for Mac|mac", "Windows for DOS PCs|pc"], "Microsoft could write for the Mac while building a rival platform.", 7, 25),
 (117, "1985–95 / WINDOWS", "Windows goes everywhere", "timeline", ["1985|Windows 1.0", "1990|Windows 3.0", "1995|Windows 95"], "Microsoft could reach people on computers they already owned.", 9, 33),
 (130, "1996–97 / THE RETURN", "Apple buys NeXT", "flow", ["NeXT|cube", "New OS foundation|code", "Jobs returns|mac"], "Apple gets new technology and brings Jobs back.", 10, 37),
 (142, "1997 / BOSTON", "Back to the keynote", "versus", ["Mac needs apps|mac", "Office needs users|doc"], "Microsoft had a reason of its own to keep Office on the Mac.", 11, 40),
 (152, "1997 / THE AGREEMENT", "Four promises in the deal", "contracts", ["Office|5-year commitment", "Patents|Cross-license", "Browser|IE as default", "Shares|$150M, nonvoting"], "Default isn't exclusive. Nonvoting stock isn't control.", 11, 41),
 (168, "CODA / THE PLATFORM", "Who gets to set the rules?", "end", ["Steve Jobs", "Bill Gates"], "The whole product and the common layer needed each other.", 12, 47)
]
# Only these beats carry camera cuts; the rest are active diagrams.
CINEMA = {
 0: ([(0,"boston","Stage"),(5.5,"boston","Dais")], ["Boston, Massachusetts","August 1997"], False, 9),
 9: ([(0,"boston","Stage"),(3.8,"boston","VideoWall")], ["Bill Gates  /  Satellite feed","Macworld Boston"], True, 18),
 18: ([(0,"terminal","AltairDetail")], ["Altair 8800","1975"], False, 22),
 28: ([(0,"garage","Workbench"),(2.4,"garage","BoardOverhead")], ["Wozniak's Apple I","California  /  1976"], False, 33),
 49: ([(0,"terminal","PCDetail")], ["IBM PC","Model 5150  /  1981"], False, 53),
 95: ([(0,"mac","Reveal"),(2.65,"mac","Detail")], ["Macintosh","January 1984"], False, 100),
 130: ([(0,"next","Reveal")], ["NeXT workstation","Apple acquisition completed in 1997"], False, 134),
 142: ([(0,"boston","StageReverse"),(3.1,"boston","Dais")], ["Macworld Boston","August 1997"], True, 149)
}

def generate():
    factor=2/3
    r=ET.Element("reel",width="1280",height="720",fps="24",duration=str(DURATION),
                 poster="13.8",background=INK,supersample="1")
    for name,font,size,weight,tracking in [
      ("mast","sans-medium",79,.018,-.028),("hero","sans-medium",65,.016,-.025),
      ("label","sans-medium",52,.014,-.018),("body","sans-medium",36,.006,-.013),
      ("tag","sans-medium",28,.008,-.01),("meta","mono",22,.004,.034)
    ]:
        add(r,"style",name=name,font=font,size=size,color=CREAM,weight=weight,tracking=tracking)
    canvas=add(r,"group",scale=factor)
    for i,(start,era,title,mode,labels,note,ch,index) in enumerate(BEATS):
        end=BEATS[i+1][0] if i+1<len(BEATS) else DURATION
        if start in CINEMA:
            clips,caption,reveal,cut_end=CINEMA[start]
            cinema(canvas,start,cut_end,title,caption,AMBER,clips,reveal)
            start=cut_end
            if start>=end:
                continue
        p=add(canvas,"group",**{"from":start,"to":end})
        bg=("#111732","#141A35","#171A38")[((max(1,ch)-1)//4)%3]
        accent=COLORS[(max(1,ch)-1)%4]
        rect(p,0,0,1920,1080,bg)
        rect(p,92,81,74,42,accent,10)
        label(p,f"{i+1:02d}",129,102,"meta",INK,"center")
        label(p,era,187,102,"meta",accent)
        label(p,"WHO SETS THE RULES?",1824,102,"meta",MUTED,"right")
        label(arrive(p,start),title,92,173,"mast")
        spatial_diagram(p,mode,labels,start,end,ch,index)
        rect(p,96,916,1728,93,"#0B1127",18)
        rect(p,117,942,6,40,accent,3)
        label(p,note,146,961,"body")
        rect(p,96,1040,1728,4,EDGE,2)
        rect(p,96,1040,"1728*t/duration",4,accent,2)
    for shot in canvas.findall("group"):
        for node in shot.iter("scene"):
            if node.get("id","").startswith("spatial"):
                continue
            for attr in ("width","height"):
                node.set(attr,f"{float(node.get(attr))*factor:.4f}")
            node.set("scale","1.5")
            # Scener culls inactive scene clocks on the layer's own interval.
            node.set("from",max(node.get("from",shot.get("from")),shot.get("from"),key=float))
            node.set("to",shot.get("to"))
    ET.indent(r,space="  ")
    output=HERE/"jobs-gates-3min.reel"
    ET.ElementTree(r).write(output,encoding="unicode")
    with output.open("a") as f:
        f.write("\n")

if __name__=="__main__":
    generate()
