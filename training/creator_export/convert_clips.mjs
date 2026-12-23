/**
 * Reads the nodes, the first skin and the animations of GLB files into JSON for `export_motion.py`.
 *
 *     node convert_clips.mjs <folder of GLB files> <folder for JSON> <name>...
 */

import fs from 'node:fs';
import path from 'node:path';

import {NodeIO} from '@gltf-transform/core';
import {ALL_EXTENSIONS} from '@gltf-transform/extensions';
import {MeshoptDecoder} from 'meshoptimizer';

/** The elements of `accessor`, each as an array of numbers. */
function elementsOf(accessor) {
    return Array.from({length: accessor.getCount()}, (_, index) => accessor.getElement(index, []));
}

/** The channels of `animation`, with nodes by their place in `places`. */
function clipOf(animation, places) {
    const channels = animation.listChannels().map(channel => {
        const sampler = channel.getSampler();
        return {
            node: places.get(channel.getTargetNode()),
            path: channel.getTargetPath(),
            interp: sampler.getInterpolation(),
            times: Array.from(sampler.getInput().getArray()),
            values: elementsOf(sampler.getOutput()),
        };
    });
    return {name: animation.getName(), channels};
}

/** The parts of `document` that motion is made from. */
function motionOf(document) {
    const root = document.getRoot();
    const nodes = root.listNodes();
    const places = new Map(nodes.map((node, index) => [node, index]));
    const parents = nodes.map(() => -1);
    nodes.forEach((node, index) => node.listChildren().forEach(child => { parents[places.get(child)] = index; }));
    const motion = {
        nodes: nodes.map((node, index) => ({
            name: node.getName(),
            parent: parents[index],
            t: node.getTranslation(),
            r: node.getRotation(),
            s: node.getScale(),
        })),
        clips: root.listAnimations().map(animation => clipOf(animation, places)),
    };
    const skin = root.listSkins()[0];
    if (skin) {
        motion.joints = skin.listJoints().map(joint => places.get(joint));
        motion.ibm = elementsOf(skin.getInverseBindMatrices());
    }
    return motion;
}

const [source, target, ...names] = process.argv.slice(2);
await MeshoptDecoder.ready;
const io = new NodeIO().registerExtensions(ALL_EXTENSIONS).registerDependencies({'meshopt.decoder': MeshoptDecoder});
for (const name of names) {
    const motion = motionOf(await io.read(path.join(source, `${name}.glb`)));
    fs.writeFileSync(path.join(target, `${name}.json`), JSON.stringify(motion));
    console.log(name, motion.clips.map(clip => clip.name).join(' '));
}
