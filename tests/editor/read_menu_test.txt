# Plan G3b2 Task 3: Add ▸ Geometry ▸ Read (09's table): each item places an Attribute node reading that name.
size 1100 980
wait 300
zoom 1
point 600 700
hold shift
key a
release shift
wait 300
menu-hover Geometry
wait 450
menu-hover Read
wait 450
expect-menu-item Position yes
expect-menu-item Index yes
expect-menu-item ID yes
expect-menu-item Rotation yes
expect-menu-item Scale yes
expect-menu-item Conv yes
expect-menu-item World Position yes
expect-menu-item World Rotation yes
expect-menu-item World Scale yes
expect-menu-item Opacity yes
expect-menu-item Pick yes
expect-menu-item Visible yes
expect-menu-item Weight yes
expect-menu-item Named Attribute yes
expect-menu-item Count yes
expect-menu-item Iteration yes
menu-click World Position
click
wait 300
expect-title last Attribute
expect-op last world.position
# its name row is edited like an Expression's text
point last op
click
wait 200
edit opacity
wait 300
expect-op last opacity
# a name the code cannot read is refused (G3b2 final review I3)
point last op
click
wait 200
edit 2a
wait 300
expect-op last opacity
point last op
click
wait 200
edit a..b
wait 300
expect-op last opacity
# Named Attribute comes with the table's name, never empty (an empty one printed "@": code that does not read)
point 300 700
hold shift
key a
release shift
wait 300
type named attribute
wait 150
menu-click Named Attribute
click
wait 300
expect-op last name
end
