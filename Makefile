EE_BIN = converter.elf
IRX = usbd kbd iomanx filexio bdm fatfs usbmass
EE_OBJS = main.o convert.o $(IRX:%=%_irx.o)
EE_LIBS = -lavformat -lavcodec -lswscale -lswresample -lavutil -lfileXio -ldebug -lkbd -lpad -lpatches -ldma -lm
EE_INCS += -Iffmpeg/out/include
EE_LDFLAGS += -Lffmpeg/out/lib

all: $(EE_BIN)

usbd_irx.c:
	$(PS2SDK)/bin/bin2c $(PS2SDK)/iop/irx/usbd.irx $@ usbd_irx

kbd_irx.c:
	$(PS2SDK)/bin/bin2c $(PS2SDK)/iop/irx/ps2kbd.irx $@ kbd_irx

iomanx_irx.c:
	$(PS2SDK)/bin/bin2c $(PS2SDK)/iop/irx/iomanX.irx $@ iomanx_irx

filexio_irx.c:
	$(PS2SDK)/bin/bin2c $(PS2SDK)/iop/irx/fileXio.irx $@ filexio_irx

bdm_irx.c:
	$(PS2SDK)/bin/bin2c $(PS2SDK)/iop/irx/bdm.irx $@ bdm_irx

fatfs_irx.c:
	$(PS2SDK)/bin/bin2c $(PS2SDK)/iop/irx/bdmfs_fatfs.irx $@ fatfs_irx

usbmass_irx.c:
	$(PS2SDK)/bin/bin2c $(PS2SDK)/iop/irx/usbmass_bd.irx $@ usbmass_irx

include $(PS2SDK)/samples/Makefile.pref
include $(PS2SDK)/samples/Makefile.eeglobal
