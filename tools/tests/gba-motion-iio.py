"""Compile the actual IIO adapter and exercise its channel selection and scaling."""
from pathlib import Path
from tempfile import TemporaryDirectory
import subprocess
adapter=Path(__file__).resolve().parents[1].joinpath('t2mgba.c').read_text()
i=adapter.index('static struct {\n    int fd[3], sampled;')
j=adapter.index('static void gba_rumble(',i)
code=adapter[i:j]
code=code.replace('static SDL_GameController* rumble_pad;\nstatic struct mRumbleIntegrator rumble;\nstatic int rumble_active;\n','')
with TemporaryDirectory() as tmp:
    root=Path(tmp)
    for dev, channels in [
        ('iio:device0', {'name':'unrelated', 'in_accel_x_raw':'999', 'in_accel_scale':'1'}),
        ('iio:device1', {'name':'icm42607p-accel', 'in_accel_scale':'0.001', 'in_accel_x_raw':'1000','in_accel_y_raw':'2000'}),
        ('iio:device2', {'name':'icm42607p-gyro', 'in_anglvel_scale':'0.01', 'in_anglvel_z_raw':'50'}),
    ]:
        p=root/dev;p.mkdir()
        for name,val in channels.items(): (p/name).write_text(val+'\n')
    (root/'motion.c').write_text('''
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <glob.h>
#include <math.h>
struct mRotationSource {
    void (*sample)(struct mRotationSource*);
    int32_t (*readTiltX)(struct mRotationSource*), (*readTiltY)(struct mRotationSource*), (*readGyroZ)(struct mRotationSource*);
};
'''+code+'''
int main(int argc,char** argv){
    assert(argc==4);
    assert(motion_open(argv[1])==7);
    rotation.sample(&rotation);
    assert(rotation.readTiltX(&rotation)==33554432);
    assert(rotation.readTiltY(&rotation)==-67108864);
    assert(rotation.readGyroZ(&rotation)==55000000);
    FILE *f=fopen(argv[2],"w"); assert(f); fputs("2000",f); fclose(f);
    assert(rotation.readTiltX(&rotation)==33554432);
    motion.sampled=0;
    assert(rotation.readTiltX(&rotation)==67108864);
    motion_close();
    assert(motion_open(argv[3])==0);
    assert(rotation.readGyroZ(&rotation)==0);
    assert(motion_units(1e30)==INT32_MAX && motion_units(-1e30)==INT32_MIN);
    return 0;
}
''')
    subprocess.run(['cc','-std=gnu11','-Wall','-Wextra','-Werror',str(root/'motion.c'),'-lm','-o',str(root/'test')],check=True)
    subprocess.run([str(root/'test'),str(root/'iio:device*'),str(root/'iio:device1/in_accel_x_raw'),str(root/'missing*')],check=True)
print('PASS: IIO discovery, scale, axis signs, frame cache, missing sensor and clamping')
