import {readFile,mkdir,copyFile} from 'node:fs/promises';
import {dirname,resolve,join} from 'node:path';
import {fileURLToPath} from 'node:url';
import {spawnSync} from 'node:child_process';

const workspace=dirname(fileURLToPath(import.meta.url));
const root=resolve(process.env.CYDOC_ROOT || join(workspace,'..','..','CyDoc'));
const packageInfo=JSON.parse(await readFile(join(root,'package.json'),'utf8'));
if(packageInfo.name!=='cydoc' || packageInfo.version!=='0.2.0') throw new Error('CyDoc 0.2.0 is required. Set CYDOC_ROOT to its built checkout.');
const command=process.argv[2] || 'build';
if(!['build','check'].includes(command)) throw new Error('Use build or check');
const result=spawnSync(process.execPath,[join(root,'tools','cli.mjs'),command,join(workspace,'cydoc.config.json')],{cwd:workspace,stdio:'inherit'});
if(result.error) throw result.error;
if(result.status!==0) process.exit(result.status || 1);
const notices=resolve(workspace,'..','Documentation','DocData','licenses');
await mkdir(notices,{recursive:true});
await copyFile(join(root,'LICENSE'),join(notices,'CyDoc-MIT.txt'));
console.log(`Documentation generated with CyDoc ${packageInfo.version}`);
