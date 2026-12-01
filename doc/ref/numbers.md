# Numbers

Arithmetic, trigonometry, logarithms, bit operations on integers, and
sequences. Integers have no size limit; reals are IEEE doubles. Angles
are in radians.

## abs

```
abs(N1) : N2                            compute absolute value
```

abs(N1) produces the absolute value of N1.

| Error | |
|---|---|
| 102 | N1 not numeric |

```icon
procedure main()
   write(abs(-3), " ", abs(-2.5), " ", abs(-2^70))
end
```

Output:

```
3 2.5 1180591620717411303424
```

## acos

```
acos(r1) : r2                           compute arc cosine
```

acos(r1) produces the arc cosine of r1 in the range of 0 to π for r1 in the range of -1 to 1.

| Errors | |
|---|---|
| 102 | r1 not real |
| 205 | \|r1\| greater than 1 |

```icon
procedure main()
   write(acos(1), " ", acos(-1))
end
```

Output:

```
0.0 3.141592654
```

**See also:** [cos()](#cos)

## asin

```
asin(r1) : r2                           compute arc sine
```

asin(r1) produces the arc sine of r1 in the range of -π/2 to π/2 for r1 in the range -1 to 1.

| Errors | |
|---|---|
| 102 | r1 not real |
| 205 | \|r1\| greater than 1 |

```icon
procedure main()
   write(asin(1))
end
```

Output:

```
1.570796327
```

**See also:** [sin()](#sin)

## atan

```
atan(r1, r2) : r3                       compute arc tangent
```

atan(r1, r2) produces the arc tangent of r1 / r2 in the range of -π to π with the sign of r1.

| Default | |
|---|---|
| `r2` | 1.0 |

| Error | |
|---|---|
| 102 | r1 or r2 not real |

```icon
procedure main()
   write(atan(1), " ", atan(1, -1), " ", atan(0, -1))
end
```

Output:

```
0.7853981634 2.35619449 3.141592654
```

**See also:** [tan()](#tan)

## cos

```
cos(r1) : r2                            compute cosine
```

cos(r1) produces the cosine of r1 in radians.

| Error | |
|---|---|
| 102 | r1 not real |

```icon
procedure main()
   write(cos(0), " ", cos(&pi))
end
```

Output:

```
1.0 -1.0
```

**See also:** [cos()](#cos)

## dtor

```
dtor(r1) : r2                           convert degrees to radians
```

dtor(r1) produces the radian equivalent of r1 given in degrees.

| Error | |
|---|---|
| 102 | r1 not real |

```icon
procedure main()
   write(dtor(180), " ", sin(dtor(90)))
end
```

Output:

```
3.141592654 1.0
```

**See also:** [rtod()](#rtod)

## exp

```
exp(r1) : r2                            compute exponential
```

exp(r1) produces e raised to the power r1.

| Errors | |
|---|---|
| 102 | r1 not real |
| 204 | overflow |

```icon
procedure main()
   write(exp(1), " ", exp(0))
end
```

Output:

```
2.718281828 1.0
```

**See also:** [log()](#log) and N1 ^ N2

## iand

```
iand(i1, i2) : i3                       compute bitwise and
```

iand(i1, i2) produces an integer consisting of the bitwise and of i1 and i2.

| Error | |
|---|---|
| 101 | i1 or i2 not integer |

```icon
procedure main()
   write(iand(12, 10), " ", iand(-1, 255))
end
```

Output:

```
8 255
```

**See also:** [icom()](#icom), [ior()](#ior), [ishift()](#ishift), and [ixor()](#ixor)

## icom

```
icom(i1) : i2                           compute bitwise complement
```

icom(i1) produces the bitwise complement of i1.

| Error | |
|---|---|
| 101 | i1 not integer |

```icon
procedure main()
   write(icom(0), " ", icom(5))
end
```

Output:

```
-1 -6
```

**See also:** [iand()](#iand), [ior()](#ior), [ishift()](#ishift), and [ixor()](#ixor)

## ior

```
ior(i1, i2) : i3                        compute bitwise inclusive or
```

ior(i1, i2) produces the bitwise inclusive or of i1 and i2.

| Error | |
|---|---|
| 101 | i1 or i2 not integer |

```icon
procedure main()
   write(ior(12, 10))
end
```

Output:

```
14
```

**See also:** [iand()](#iand), [icom()](#icom), [ishift()](#ishift), and [ixor()](#ixor)

## ishift

```
ishift(i1, i2) : i3                     shift bits
```

ishift(i1, i2) produces the result of shifting the bits in i1 by i2 positions. Positive values of i2 shift to the left with zero fill; negative values shift to the right with sign extension. Vacated bit positions are zero-filled.

| Error | |
|---|---|
| 101 | i1 or i2 not integer |

```icon
procedure main()
   write(ishift(1, 4), " ", ishift(16, -2), " ", ishift(-16, -2), " ", ishift(1, 70))
end
```

Output:

```
16 4 -4 1180591620717411303424
```

**See also:** [iand()](#iand), [icom()](#icom), [ior()](#ior), and [ixor()](#ixor)

## ixor

```
ixor(i1, i2) : i3                       compute bitwise exclusive or
```

ixor(i1, i2) produces the bitwise exclusive or of i1 and i2.

| Error | |
|---|---|
| 101 | i1 or i2 not integer |

```icon
procedure main()
   write(ixor(12, 10))
end
```

Output:

```
6
```

**See also:** [iand()](#iand), [icom()](#icom), [ior()](#ior), and [ishift()](#ishift)

## log

```
log(r1, r2) : r3                        compute logarithm
```

log(r1, r2) produces the logarithm of r1 to the base r2.

| Default | |
|---|---|
| `r2` | e |

| Errors | |
|---|---|
| 102 | r1 or r2 not real |
| 205 | r1 \<= 0 or r2 \<= 1 |

```icon
procedure main()
   write(log(&e), " ", log(8, 2), " ", log(100, 10))
end
```

Output:

```
1.0 3.0 2.0
```

**See also:** [exp()](#exp)

## rtod

```
rtod(r1) : r2                           convert radians to degrees
```

rtod(r1) produces the degree equivalent of r1 given in radians.

| Error | |
|---|---|
| 102 | r1 not real |

```icon
procedure main()
   write(rtod(&pi))
end
```

Output:

```
180.0
```

**See also:** [dtor()](#dtor)

## seq

```
seq(i1, i2) : i3, i4, ...               generate sequence of integers
```

seq(i1, i2) generates an endless sequence of integers starting at i1 with increments of i2.

| Defaults | |
|---|---|
| `i1` | 1 |
| `i2` | 1 |

| Errors | |
|---|---|
| 101 | i1 or i2 not integer |
| 211 | i2 = 0 |

```icon
procedure main()
   every writes(seq() \ 3, " ")
   every writes(seq(10, -3) \ 4, " ")
   write()
end
```

Output:

```
1 2 3 10 7 4 1 
```

**See also:** i1 to i2 by i3

## sin

```
sin(r1) : r2                            compute sine
```

sin(r1) produces the sine of r1 given in radians.

| Error | |
|---|---|
| 102 | r1 not real |

```icon
procedure main()
   write(sin(&pi / 2), " ", sin(0))
end
```

Output:

```
1.0 0.0
```

**See also:** [asin()](#asin)

## sqrt

```
sqrt(r1) : r2                           compute square root
```

sqrt(r1) produces the square root of r1.

| Errors | |
|---|---|
| 102 | r1 not real |
| 205 | r1 \< 0 |

```icon
procedure main()
   write(sqrt(16), " ", sqrt(2))
end
```

Output:

```
4.0 1.414213562
```

**See also:** N1 ^ N2

## tan

```
tan(r1) : r2                            compute tangent
```

tan(r1) produces the tangent of r1 given in radians.

| Errors | |
|---|---|
| 102 | r1 not real |
| 204 | r1 a singular point of tangent |

```icon
procedure main()
   write(tan(0), " ", tan(&pi / 4))
end
```

Output:

```
0.0 1.0
```

**See also:** [atan()](#atan)

