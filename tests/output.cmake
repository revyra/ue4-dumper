# Reads the dump that the library left of the host, and compares it with what
# tests/host/host.cpp puts into its engine. Run as a script, with `dump`.
file(READ "${dump}" text)

function(expect expected)
  string(JSON actual GET "${text}" ${ARGN})

  if(NOT actual STREQUAL expected)
    list(JOIN ARGN "." member)
    message(FATAL_ERROR "${member} is ${actual}, and not ${expected}.")
  endif()
endfunction()

function(expect_length expected)
  string(JSON actual LENGTH "${text}" ${ARGN})

  if(NOT actual EQUAL expected)
    list(JOIN ARGN "." member)
    message(FATAL_ERROR "${member} has ${actual} elements, and not ${expected}.")
  endif()
endfunction()

expect(host image name)
expect(21 objects)
expect(0 unreadable)

# The types of the host come behind those that every engine has.
expect_length(10 classes)
expect(/Script/Host.Hero classes 9 path)
expect(/Script/CoreUObject.Object classes 9 super)
expect(64 classes 9 size)
expect(Health classes 9 properties 0 name)
expect(IntProperty classes 9 properties 0 type)
expect(48 classes 9 properties 0 offset)

expect_length(2 structs)
expect(/Script/CoreUObject.Vector structs 0 path)
expect(Z structs 0 properties 2 name)

expect_length(2 functions)
expect(/Script/Host.Hero.Jump functions 1 path)

expect_length(3 enums)
expect(/Script/Host.Mood enums 2 path)
expect(Angry enums 2 constants 1 name)
expect(1 enums 2 constants 1 value)
