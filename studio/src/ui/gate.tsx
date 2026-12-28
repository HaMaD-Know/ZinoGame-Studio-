import { Component, type ReactNode } from 'react'
/** If a script editor breaks, the rest of the Studio keeps working and nothing is lost. */
export class CodeEditorGate extends Component<{ children: ReactNode }, { error?: Error }> {
  override state: { error?: Error } = {}
  static getDerivedStateFromError(error: Error) { return { error } }
  override render() { return this.state.error ? <div className="file empty"><h2>This editor stopped working</h2><p>{this.state.error.message}</p><button className="main" onClick={() => this.setState({ error: undefined })}>Open it again</button></div> : this.props.children }
}
