# GemRB - Infinity Engine Emulator
# Copyright (C) 2026 The GemRB Project
#
# This program is free software; you can redistribute it and/or
# modify it under the terms of the GNU General Public License
# as published by the Free Software Foundation; either version 2
# of the License, or (at your option) any later version.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License
# along with this program; if not, write to the Free Software
# Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301, USA.
#

# IWD5E: new file. BarSides.py - at widths between those of the window packs the bottom bars are
# narrower than the space between the side panels. Two narrow windows continue them on both sides.

import GemRB
import GameCheck
import GUICommon
from GUIDefines import *
from ie_restype import RES_MOS

# action bar and container window backgrounds, the packs have no other way to tell
Backgrounds = {
	"GUIW08": ("GUWBTP18", "GUCONTB8"),
	"GUIW10": ("GUWBTP10", "GUCONTB0"),
}

FirstID = 2000
Sides = []
LastBackground = None

def Create ():
	"""Creates the side windows, if there is any space to fill."""
	global Sides

	Sides = []
	pack = GUICommon.GetWindowPack ()
	if GemRB.GetSystemVariable (SV_RENDERSCALE) < 2 or not GameCheck.IsIWD1 () or pack not in Backgrounds:
		return
	if not all (GemRB.HasResource (bg, RES_MOS) for bg in Backgrounds[pack]):
		return

	bar = GemRB.GetView ("ACTWIN").GetFrame ()
	left = GemRB.GetView ("OPTWIN").GetFrame ()
	right = GemRB.GetView ("PORTWIN").GetFrame ()
	start = left['x'] + left['w']
	end = bar['x'] + bar['w']
	# the art wraps around: each side shows the opposite end of the bar
	for x, width, shift in ((start, bar['x'] - start, bar['x'] - start - bar['w']), (end, right['x'] - end, 0)):
		if width <= 0:
			continue
		number = FirstID + 10 * len (Sides)
		frame = {'x' : x, 'y' : bar['y'], 'w' : width, 'h' : bar['h']}
		window = GemRB.CreateView (number, IE_GUI_WINDOW, frame)
		window.SetFlags (WF_BORDERLESS|IE_GUI_VIEW_IGNORE_EVENTS, OP_OR)
		window.AddAlias ("HIDE_CUT", 10 + len (Sides))
		views = []
		for i in (1, 2):
			frame = {'x' : shift, 'y' : 0, 'w' : bar['w'], 'h' : bar['h']}
			view = window.AddSubview (GemRB.CreateView (number + i, IE_GUI_VIEW, frame))
			views.append (view)
		Sides.append ((window, views))

def Cover (parts):
	"""Shows the sides next to the given bars: pairs of a frame and a background, from the top."""
	top = parts[0][0]['y']
	height = sum (frame['h'] for frame, _ in parts)
	for window, views in Sides:
		# the views go first, a window would scroll to keep taller ones in reach
		for i, view in enumerate (views):
			frame = view.GetFrame ()
			frame['y'] = parts[i][0]['y'] - top if i < len (parts) else 0
			frame['h'] = parts[i][0]['h'] if i < len (parts) else 0
			view.SetFrame (frame)
			view.SetBackground (parts[i][1] if i < len (parts) else None)
		frame = window.GetFrame ()
		frame['y'] = top
		frame['h'] = height
		window.SetFrame (frame)
		window.ScrollTo (0, 0)

def CoverBars (background):
	global LastBackground

	LastBackground = background
	if Sides:
		action = Backgrounds[GUICommon.GetWindowPack ()][0]
		Cover (((GemRB.GetView ("MSGWIN").GetFrame (), background), (GemRB.GetView ("ACTWIN").GetFrame (), action)))

def CoverContainer (window):
	if Sides:
		Cover (((window.GetFrame (), Backgrounds[GUICommon.GetWindowPack ()][1]),))
		SetVisible (True)

def Restore ():
	CoverBars (LastBackground)
	SetVisible (True)

def SetVisible (visible):
	for window, _ in Sides:
		window.SetVisible (visible)
