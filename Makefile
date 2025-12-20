SDKINC = SDK:Include/include_h
SDKLOCAL = SDK:local/common/include

CFLAGS = -O2 -Wall -Wextra -D__USE_BASETYPE__ -D__USE_INLINE__ -I$(SDKINC) -I$(SDKLOCAL) -Iinclude
LDFLAGS =

OBJS = main.o

AmiWriterMUI: $(OBJS)
	gcc $(OBJS) -o AmiWriterMUI $(LDFLAGS)

main.o: main.c
	gcc $(CFLAGS) -c main.c -o main.o

clean:
	rm -f AmiWriterMUI $(OBJS)
